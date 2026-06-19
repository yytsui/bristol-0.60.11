/*
 * bristol_glue.h - in-process control surface for the Bristol synth engine.
 *
 * Replaces the daemon + TCP-socket model: the engine is initialised in-process,
 * driven by a single audio callback (like the JACK shim), and controlled by
 * direct message injection instead of sockets. Safe to call from C++ (extern "C").
 */
#ifndef BRISTOL_GLUE_H
#define BRISTOL_GLUE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Synth algorithm ids (see include/bristol/bristol.h) */
#define BG_MINI     0x0000
#define BG_PROPHET  0x0002
#define BG_JUNO     0x0004

/*
 * Initialise the engine once. samplerate/blockframes match the host audio
 * callback; voices is the polyphony (e.g. 16). Returns 0 on success.
 */
int  bristol_init(int samplerate, int blockframes, int voices);

/*
 * Perform the GUI handshake (HELLO/MIDICHANNEL/REQSTART/INIT_ALGO) for a synth
 * algorithm id (BG_MINI/BG_PROPHET/BG_JUNO) on the given midi channel.
 * Returns the engine connection id (sid) or -1.
 */
int  bristol_load_synth(int synthtype, int midichannel);

/*
 * Render one block of stereo audio. out is interleaved-deinterleaved into the
 * two supplied buffers; frames must be <= the blockframes used at init.
 */
void bristol_render(float *outL, float *outR, int frames);

/* MIDI note events (channel 0-15, note/velocity 0-127). */
void bristol_note_on (int channel, int note, int velocity);
void bristol_note_off(int channel, int note);

/*
 * Set a synth parameter: operator index + controller index, value 0.0-1.0.
 * This mirrors the brighton GUI -> engine bristolMsg (operator/controller/value).
 */
void bristol_set_param(int sid, int op, int controller, float value);

/*
 * Apply a minimal "make it audible" demo patch for the given synth type. This
 * is a stopgap until real per-synth patch loading / GUIs exist: it sets the amp
 * envelope, opens the filter, and flips the per-synth master/mix gates so a note
 * sounds. synthtype is BG_MINI / BG_PROPHET / BG_JUNO.
 */
void bristol_apply_demo_patch(int sid, int synthtype);

int  bristol_active_voices(void);

void bristol_shutdown(void);

#ifdef __cplusplus
}
#endif
#endif /* BRISTOL_GLUE_H */
