/*
 * bristol_stubs.c - replacements for the daemon/transport/device layer that the
 * in-process build does not use. The engine objects reference these symbols, but
 * none are reached on the in-process audio path (no sockets, no ALSA/OSS/JACK
 * device, no signal handlers, no MIDI reader thread). They are defined here as
 * no-ops so the engine static lib links into a host/JUCE/Android target.
 *
 * The two globals (exitReq, outputfile) normally live in the daemon bristol.c.
 */

#include "config.h"
#include "bristolmidi.h"

/* --- Android (Bionic) compatibility ---
 * Bionic dropped the legacy BSD index()/rindex() (they are strchr/strrchr) and
 * has no pthread_cancel(). The engine references all three; provide them here
 * for Android only (the host libc already has them). */
#ifdef __ANDROID__
#include <string.h>
#include <pthread.h>
char *index (const char *s, int c) { return strchr  (s, c); }
char *rindex(const char *s, int c) { return strrchr (s, c); }
int   pthread_cancel(pthread_t t)  { (void) t; return 0; }
#endif

/* --- daemon globals --- */
int   exitReq    = 0;
char *outputfile = (char *) 0;

/* transport global state, normally defined in libbristolmidi/interface.c.
 * midiRoutines.c references it; zero-init is fine since we use the "SLab"
 * string match (not SysID) for in-process control messages. */
bristolMidiMain bmidi;

/* --- audio device backend (we call doAudioOps directly instead) --- */
int  audioOpen (void *a, int b, int c) { (void)a;(void)b;(void)c; return -1; }
int  audioClose(void *a, int b)        { (void)a;(void)b; return 0; }
int  audioRead (int a, char *b, int c) { (void)a;(void)b;(void)c; return 0; }
int  audioWrite(int a, char *b, int c) { (void)a;(void)b;(void)c; return 0; }

/* --- MIDI/control socket transport (replaced by direct midiMsgHandler calls) --- */
int  bristolMidiOpen(char *a,int b,int c,int d,int(*e)(),void*f){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return -1;}
int  bristolMidiClose(int a) { (void)a; return 0; }
int  bristolMidiDevRead(int a, bristolMidiMsg *b) { (void)a;(void)b; return -1; }
int  bristolMidiSendMsg(int a,int b,int c,int d,int e){(void)a;(void)b;(void)c;(void)d;(void)e;return 0;}
int  bristolMidiOption(int a, int b, int c) { (void)a;(void)b;(void)c; return 0; }
void bristolMidiPrint(void *a) { (void)a; }
void bristolMidiRegisterForwarder(int(*a)()) { (void)a; }
int  acceptConnection(int a) { (void)a; return -1; }

/* --- MIDI reader-thread redistribution (no reader thread in-process) --- */
int  checkcallbacks(void *a) { (void)a; return 0; }
int  midiCheck(void) { return 0; }

/* --- GM2 CC mapping (only reached via raw MIDI-CC path, not our SLab path) --- */
void bristolMidiToGM2(int a[128], int b[128], unsigned char c[128][128], bristolMidiMsg *d)
{ (void)a;(void)b;(void)c;(void)d; }
void bristolMidiPrintGM2(void) { }

/* --- audio device start hook (no device backend in-process) --- */
int  setAudioStart2(int a, int b) { (void)a;(void)b; return 0; }

/* --- misc daemon/thread helpers not exercised in-process --- */
void alterAllNotes(void *a) { (void)a; }
void inthandler(int a) { (void)a; }
void midithreadexit(void) { }
