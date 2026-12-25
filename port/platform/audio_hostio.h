/* The host side of the audio (audio_hostio.c, compiled as host code: the C
 * runtime's files and the window's sound), for host.c and audio_out.c.  No
 * libultra types. */
#ifndef AUDIO_HOSTIO_H
#define AUDIO_HOSTIO_H

/* host.c's option loop: 1 when argv[*i] is an audio option (and its value, *i moved past it) */
int port_audio_option(int argc, char **argv, int *i);
/* host.c, starting the window: whether this run plays sound (paced, shown, no pictures saved, not muted) */
int port_audio_live_wanted(int paced, int dumps);

enum {
    PORT_AUDIO_NO_ASP = 1,  /* --no-asp: audio tasks are dropped (as before stage 4) */
    PORT_AUDIO_CAPTURE = 2, /* --audio-capture: each task's inputs and results to a file */
    PORT_AUDIO_STREAM = 4   /* the AI's buffers are wanted (--wav or the window's sound) */
};
int port_audio_host_flags(void);
/* the capture file: the next bytes (audio_out.c's records) */
void port_audio_cap_write(const void *p, unsigned n);
/* a task's records are complete (the file closes after --audio-capture-max tasks) */
void port_audio_cap_end(void);
/* one AI buffer (big-endian 16-bit L,R pairs) at rate Hz: to the WAV file and the window's sound */
void port_audio_host_ai(const unsigned char *be, unsigned bytes, unsigned rate);
void port_audio_host_log(const char *what, unsigned a, unsigned b);

#endif
