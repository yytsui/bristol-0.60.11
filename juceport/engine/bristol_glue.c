/*
 * bristol_glue.c - see bristol_glue.h.
 *
 * The engine is normally driven by brighton over a TCP socket; the startup
 * handshake lives in brighton/brightonRoutines.c:initConnection() and is:
 *     HELLO|voices  ->  MIDICHANNEL  ->  REQSTART  ->  INIT_ALGO|synthtype
 * each sent via bristolMidiSendMsg(fd, chan, 127, 0, command). We replay that
 * sequence by constructing bristolMidiMsg structs and calling midiMsgHandler()
 * directly (the same entry the socket reader uses). Audio is pulled by calling
 * doAudioOps() from the host callback, exactly like libbristolaudio's JACK
 * audioShim().
 */
#include "config.h"
#include "bristol.h"
#include "bristolmidi.h"
#include "bristolmidiapi.h"
#include "bristolblo.h"
#include "bristol_glue.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* Engine externs (declared loosely in the engine headers). */
extern void generateBLOwaveforms(int, float, int, float, int, float, int);
extern void initAudioThread(audioMain *);
extern void initMidiRoutines(audioMain *, midiHandler *);
extern int  midiMsgHandler(bristolMidiMsg *, audioMain *);
extern int  doAudioOps(audioMain *, float *, float *);
extern bristolMidiHandler bristolMidiRoutines;
/* jack_ringbuffer_create() is declared in bristol/ringbuffer.h (via bristol.h) */

/* NOT static: the engine references a global `audiomain` (defined in the daemon
 * bristol.c, which we don't compile). This is that instance. */
audioMain audiomain;
static float    *mixbuf   = NULL;   /* interleaved stereo scratch */
static float    *inbuf    = NULL;   /* mono input (silence) */
static int       g_frames = 0;
static int       g_sid    = -1;

/* Build the SLab SysID bytes ("SLab") the engine's midiSystem() looks for. */
static void set_slab(bristolMidiMsg *m)
{
    m->params.bristol.SysID = 'S';
    m->params.bristol.L     = 'L';
    m->params.bristol.a     = 'a';
    m->params.bristol.b     = 'b';
}

/* Deliver a SLab control/system message (operator/controller/value 14-bit). */
static void send_control(int channel, int op, int controller, int value)
{
    bristolMidiMsg m;
    memset(&m, 0, sizeof(m));
    m.command = MIDI_SYSEX;                 /* -> event 7 -> midiSystem() */
    set_slab(&m);
    m.params.bristol.channel   = channel;
    m.params.bristol.from      = 0;
    m.params.bristol.operator  = op;
    m.params.bristol.controller= controller;
    value &= C_RANGE_MIN_1;
    m.params.bristol.valueLSB  = value & 0x7f;
    m.params.bristol.valueMSB  = (value >> 7) & 0x7f;
    midiMsgHandler(&m, &audiomain);
}

int bristol_init(int samplerate, int blockframes, int voices)
{
    memset(&audiomain, 0, sizeof(audiomain));

    audiomain.samplerate  = samplerate;
    audiomain.samplecount = blockframes;
    audiomain.segmentsize = blockframes * sizeof(float);
    audiomain.preload     = 4;
    audiomain.outgain     = 4;
    audiomain.ingain      = 0;
    audiomain.voiceCount  = voices;
    audiomain.flags       = 0;            /* no ALSA/OSS/JACK device */
    audiomain.debuglevel  = getenv("BRISTOL_DEBUG") ? atoi(getenv("BRISTOL_DEBUG")) : 0;

    /* Band-limited oscillator wavetables (defaults from bristol.c main()). */
    generateBLOwaveforms(31, BRISTOL_VPO, 84, 1.5f, 3, 0.8f, samplerate);

    /* Control<->audio ringbuffers (normally created in midithread.c). */
    audiomain.rb   = jack_ringbuffer_create(8192);
    audiomain.rbfp = jack_ringbuffer_create(8192);

    /* Register MIDI/system callbacks (bmr[0..7]) and key/freq maps. */
    initMidiRoutines(&audiomain, bristolMidiRoutines.bmr);

    /* opCount sizes the operator palette array allocated inside
     * initAudioThread(). audioThread() normally sets this to BRISTOL_SYNTHCOUNT
     * before calling initAudioThread; since we bypass audioThread() we must set
     * it ourselves or the palette array is zero-length and initPalette()
     * overflows it (garbage operator pointers -> crash). */
    audiomain.opCount = BRISTOL_SYNTHCOUNT;

    /* Build operator palette + voice free-list. */
    initAudioThread(&audiomain);

    /* Must be BRISTOL_EXIT during the HELLO handshake: bristolSystem() only
     * registers the connection (sets the HELLO flag) when atStatus == EXIT.
     * Flipped to BRISTOL_OK after the synth loads (see bristol_load_synth). */
    audiomain.atStatus = BRISTOL_EXIT;
    audiomain.mtStatus = BRISTOL_OK;

    g_frames = blockframes;
    mixbuf = (float *) calloc((size_t) blockframes * 2, sizeof(float));
    inbuf  = (float *) calloc((size_t) blockframes,     sizeof(float));
    return (mixbuf && inbuf) ? 0 : -1;
}

int bristol_load_synth(int synthtype, int midichannel)
{
    /* Mirror brighton initConnection(): HELLO -> MIDICHANNEL -> REQSTART -> INIT_ALGO.
     *
     * Subtlety: HELLO is only registered when atStatus == BRISTOL_EXIT
     * (bristolsystem.c), but initBristolAudio() (run by INIT_ALGO) requires
     * atStatus == BRISTOL_OK or it bails without building the synth. So we flip
     * the flag between the two. Once HELLO sets the connection's HELLO bit, the
     * later messages pass regardless of atStatus. */
    send_control(midichannel, BRISTOL_SYSTEM, 0, BRISTOL_HELLO | audiomain.voiceCount);

    /* The engine assigns a sid to the newly-allocated Baudio; it's the head of
     * audiolist after HELLO. */
    g_sid = (audiomain.audiolist != NULL) ? audiomain.audiolist->sid : 0;

    audiomain.atStatus = BRISTOL_OK;
    audiomain.atReq    = BRISTOL_OK;

    send_control(g_sid, BRISTOL_SYSTEM, 0, BRISTOL_MIDICHANNEL | midichannel);
    send_control(g_sid, BRISTOL_SYSTEM, 0, BRISTOL_REQSTART);
    send_control(g_sid, BRISTOL_SYSTEM, 0, BRISTOL_INIT_ALGO | synthtype);

    /* HELLO sets BRISTOL_HOLDDOWN on the Baudio, which mutes its voices in
     * doAudioOps(); it is normally cleared at the end of initBristolAudio().
     * Clear it explicitly across audiolist to be certain the synth is audible. */
    {
        Baudio *b;
        for (b = audiomain.audiolist; b != NULL; b = b->next) {
            b->mixflags &= ~BRISTOL_HOLDDOWN;
            /* Per-synth output gain: the final mix in doAudioOps does
             * outbuf += leftbuf * baudio->gain, and the "default to 1.0 if 0"
             * fallback is commented out — so a zero (bzero) gain mutes
             * everything. The GUI normally sets it via a controller; default
             * it here. */
            if (b->gain == 0.0f) b->gain = 1.0f;
            if (getenv("A440")) b->mixflags |= A_440;   /* output-path self-test */
        }
    }
    return g_sid;
}

int bristol_active_voices(void)
{
    int n = 0; bristolVoice *v;
    for (v = audiomain.playlist; v != NULL; v = v->next) n++;
    return n;
}

void bristol_apply_demo_patch(int sid, int synthtype)
{
    /* Operator layouts (from each synth's *Init): amp = ADSR -> DCA.
     * Per-operator params (op < soundCount) hit that operator's param():
     *   ADSR: 0=attack 1=decay 2=sustain 3=release 4=gain;  filter: 0=cutoff 1=res;  DCA: 0=gain.
     * Global params (op >= soundCount) hit the synth's global controller. */
    switch (synthtype) {
    case BG_MINI: /* soundCount 7-8; amp op5->op6, filter op4. Mini global swaps op/ctrl. */
        bristol_set_param(sid, 5, 0, 0.04f);
        bristol_set_param(sid, 5, 2, 0.90f);
        bristol_set_param(sid, 5, 4, 0.90f);
        bristol_set_param(sid, 3, 0, 0.04f);
        bristol_set_param(sid, 3, 2, 0.80f);
        bristol_set_param(sid, 4, 0, 0.85f);
        bristol_set_param(sid, 6, 0, 1.00f);
        bristol_set_param(sid, 12, 7, 1.0f);  /* MASTER_ONOFF (swapped op/ctrl) */
        bristol_set_param(sid, 12, 10, 1.0f); /* MIX_OSC1 */
        bristol_set_param(sid, 12, 11, 1.0f); /* MIX_OSC2 */
        bristol_set_param(sid, 8, 0, 0.8f);   /* extgain */
        break;
    case BG_PROPHET: /* soundCount 8; amp op5->op6, filter op4; global op=126, no MASTER_ONOFF */
        bristol_set_param(sid, 5, 0, 0.04f);
        bristol_set_param(sid, 5, 2, 0.90f);
        bristol_set_param(sid, 5, 4, 0.90f);
        bristol_set_param(sid, 3, 0, 0.04f);
        bristol_set_param(sid, 3, 2, 0.80f);
        bristol_set_param(sid, 4, 0, 0.85f);  /* filter cutoff */
        bristol_set_param(sid, 4, 1, 0.30f);  /* filter resonance */
        bristol_set_param(sid, 6, 0, 1.00f);  /* DCA gain */
        bristol_set_param(sid, 126, 20, 0.80f); /* mix_a (osc A) */
        bristol_set_param(sid, 126, 21, 0.50f); /* mix_b (osc B) */
        bristol_set_param(sid, 126, 36, 0.80f); /* master gain */
        break;
    case BG_JUNO: /* soundCount 9; amp op4->op5, filter op3; global op=126, MASTER_ONOFF=17 */
        bristol_set_param(sid, 4, 0, 0.04f);
        bristol_set_param(sid, 4, 2, 0.90f);
        bristol_set_param(sid, 4, 4, 0.90f);
        bristol_set_param(sid, 3, 0, 0.85f);  /* VCF cutoff */
        bristol_set_param(sid, 3, 1, 0.30f);  /* VCF resonance */
        bristol_set_param(sid, 5, 0, 1.00f);  /* DCA gain */
        bristol_set_param(sid, 126, 17, 1.0f); /* MASTER_ONOFF (required) */
        bristol_set_param(sid, 126, 15, 1.0f); /* level */
        break;
    default:
        break;
    }
}

void bristol_render(float *outL, float *outR, int frames)
{
    int i;
    if (frames > g_frames) frames = g_frames;

    memset(mixbuf, 0, (size_t) frames * 2 * sizeof(float));
    memset(inbuf,  0, (size_t) frames * sizeof(float));

    doAudioOps(&audiomain, mixbuf, inbuf);

    /* Bristol renders at high internal amplitude; the device backends scale by
     * outgain/32768 (cf. the JACK audioShim). Apply the same so output sits in
     * roughly [-1, 1] for JUCE / plugin hosts. */
    {
        float g = (audiomain.outgain < 1) ? (1.0f / 32768.0f)
                                          : (float) audiomain.outgain / 32768.0f;
        for (i = 0; i < frames; i++) {
            outL[i] = mixbuf[i * 2]     * g;
            outR[i] = mixbuf[i * 2 + 1] * g;
        }
    }
}

void bristol_note_on(int channel, int note, int velocity)
{
    bristolMidiMsg m;
    memset(&m, 0, sizeof(m));
    m.command = MIDI_NOTE_ON;               /* -> event 1 -> midiNoteOn() */
    m.channel = channel;
    m.params.key.key      = note;
    m.params.key.velocity = velocity;
    midiMsgHandler(&m, &audiomain);
}

void bristol_note_off(int channel, int note)
{
    bristolMidiMsg m;
    memset(&m, 0, sizeof(m));
    m.command = MIDI_NOTE_OFF;              /* -> event 0 -> midiNoteOff() */
    m.channel = channel;
    m.params.key.key      = note;
    m.params.key.velocity = 0;
    midiMsgHandler(&m, &audiomain);
}

void bristol_set_param(int sid, int op, int controller, float value)
{
    int v = (int) (value * (float) C_RANGE_MIN_1 + 0.5f);
    if (v < 0) v = 0; if (v > C_RANGE_MIN_1) v = C_RANGE_MIN_1;
    send_control(sid, op, controller, v);
}

void bristol_shutdown(void)
{
    free(mixbuf); mixbuf = NULL;
    free(inbuf);  inbuf  = NULL;
}
