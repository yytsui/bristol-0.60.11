/* Standalone desktop harness: init engine, load Mini, play a note, measure RMS,
 * write a 16-bit WAV so the result can be listened to. Proves the in-process
 * engine renders audio with no JUCE / Android / sockets involved. */
#include "bristol_glue.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <signal.h>
#include <execinfo.h>
#include <unistd.h>

static void segv(int s){ void *bt[40]; int n=backtrace(bt,40);
  fprintf(stderr,"\n*** SIGSEGV — backtrace ***\n");
  backtrace_symbols_fd(bt,n,2); _exit(139); }

#define SR     44100
#define BLK    256
#define SECS   2

static void put32(FILE *f, unsigned v){fputc(v&255,f);fputc((v>>8)&255,f);fputc((v>>16)&255,f);fputc((v>>24)&255,f);}
static void put16(FILE *f, unsigned v){fputc(v&255,f);fputc((v>>8)&255,f);}

int main(void)
{
    int totalFrames = SR * SECS, i, n;
    float L[BLK], R[BLK];
    double sumsq = 0.0; long cnt = 0; float peak = 0.0f;

    setbuf(stdout, NULL); setbuf(stderr, NULL);
    signal(SIGSEGV, segv);

    int synth = BG_MINI;
    const char *s = getenv("SYNTH");
    if (s && !strcmp(s, "prophet")) synth = BG_PROPHET;
    else if (s && !strcmp(s, "juno")) synth = BG_JUNO;

    printf("init: %s\n", bristol_init(SR, BLK, 16) == 0 ? "ok" : "FAIL");
    int sid = bristol_load_synth(synth, 0);
    printf("synth=%d sid=%d\n", synth, sid);

    if (!getenv("NOPATCH"))
        bristol_apply_demo_patch(sid, synth);
    printf("load mini -> sid=%d, audiolist=%p\n", sid, (void*)0);

    FILE *wav = fopen("/tmp/bristol_mini.wav", "wb");
    int dataBytes = totalFrames * 2 * 2; /* stereo 16-bit */
    fwrite("RIFF",1,4,wav); put32(wav, 36+dataBytes); fwrite("WAVE",1,4,wav);
    fwrite("fmt ",1,4,wav); put32(wav,16); put16(wav,1); put16(wav,2);
    put32(wav,SR); put32(wav,SR*4); put16(wav,4); put16(wav,16);
    fwrite("data",1,4,wav); put32(wav,dataBytes);

    /* note on at 0.1s, off at 1.5s */
    int frame = 0;
    for (n = 0; n < totalFrames; n += BLK) {
        if (frame <= SR/10 && frame + BLK > SR/10)        bristol_note_on(0, 60, 100);
        if (frame <= SR*3/2 && frame + BLK > SR*3/2)      bristol_note_off(0, 60);

        bristol_render(L, R, BLK);
        if (frame == (SR/10/BLK + 1)*BLK) {
            extern int bristol_active_voices(void);
            fprintf(stderr, "[mark] active voices after note-on: %d\n",
                    bristol_active_voices());
        }
        for (i = 0; i < BLK; i++) {
            float s = L[i];
            sumsq += (double)s*s; cnt++;
            if (fabsf(s) > peak) peak = fabsf(s);
            short l = (short)(L[i]*32767.0f), r = (short)(R[i]*32767.0f);
            put16(wav, (unsigned short)l); put16(wav, (unsigned short)r);
        }
        frame += BLK;
    }
    fclose(wav);

    double rms = sqrt(sumsq / (double)cnt);
    printf("rendered %d frames  RMS=%.6f  peak=%.6f\n", totalFrames, rms, peak);
    printf("wav: /tmp/bristol_mini.wav\n");
    printf(rms > 1e-5 ? "RESULT: AUDIO PRESENT\n" : "RESULT: SILENT (no audio)\n");
    bristol_shutdown();
    return rms > 1e-5 ? 0 : 2;
}
