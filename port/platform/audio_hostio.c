/* The host side of the audio (stage 4, docs/port.md "Stage 4: audio"),
 * compiled as host code like host.c: the audio options, the WAV file
 * (--wav), the capture file (--audio-capture, for the test oracle) and the
 * window's sound (jfg_live.dll's jfg_live_audio).  All of its data is
 * host-only (.data$zzhost: a saved state neither holds nor restores it).
 *
 * The WAV writer is from the Blast Corps port's src/audio/port_audio.c
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "plat_host.h"
#include "audio_hostio.h"

#define HOSTONLY __attribute__((section(".data$zzhost")))

HOSTONLY static const char *g_wav_path;
HOSTONLY static const char *g_cap_path;
HOSTONLY static FILE *g_wav;
HOSTONLY static FILE *g_cap;
HOSTONLY static unsigned g_wav_bytes;
HOSTONLY static unsigned g_wav_rate;
HOSTONLY static unsigned g_cap_max;
HOSTONLY static unsigned g_cap_n;
HOSTONLY static int g_mute;
HOSTONLY static int g_no_asp;
HOSTONLY static int g_sound_test;
HOSTONLY static int g_live_on;
HOSTONLY static short *g_buf;
HOSTONLY static unsigned g_buf_cap;

int port_audio_option(int argc, char **argv, int *i) {
    const char *a = argv[*i];
    if (!strcmp(a, "--wav") && *i + 1 < argc) {
        g_wav_path = argv[++*i];
    } else if (!strcmp(a, "--audio-capture") && *i + 1 < argc) {
        g_cap_path = argv[++*i];
    } else if (!strcmp(a, "--audio-capture-max") && *i + 1 < argc) {
        g_cap_max = (unsigned) strtoul(argv[++*i], NULL, 0);
    } else if (!strcmp(a, "--mute")) {
        g_mute = 1;
    } else if (!strcmp(a, "--no-asp")) {
        g_no_asp = 1;
    } else if (!strcmp(a, "--sound-test")) {
        /* the window's sound path in any paced window (hidden or saving pictures too), with silence queued to the
           device and the queue's figures logged every minute (jfg_live.dll reads JFG_SOUND_TEST) */
        g_sound_test = 1;
        SetEnvironmentVariableA("JFG_SOUND_TEST", "1");
    } else {
        return 0;
    }
    return 1;
}

int port_audio_live_wanted(int paced, int dumps) {
    char w[32];
    DWORD n = GetEnvironmentVariableA("JFG_WINDOW", w, sizeof w);
    int hidden = n > 0 && n < sizeof w && !strcmp(w, "hidden");
    g_live_on = paced && (g_sound_test || (!dumps && !hidden)) && !g_mute && !g_no_asp && !host_opts.audio_off;
    host_log("audio: %s\n", !g_live_on ? "no sound in this run (hidden, unpaced, saving pictures or muted)"
                            : g_sound_test ? "sound test (the window's sound path, silence to the device)"
                                           : "sound on (the window plays the AI's buffers)");
    return g_live_on;
}

static void put32(unsigned char *p, unsigned v) {
    p[0] = (unsigned char) v, p[1] = (unsigned char) (v >> 8), p[2] = (unsigned char) (v >> 16);
    p[3] = (unsigned char) (v >> 24);
}

static void wav_header(void) {
    unsigned char h[44];
    memcpy(h, "RIFF", 4);
    put32(h + 4, 36 + g_wav_bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16);
    h[20] = 1, h[21] = 0, h[22] = 2, h[23] = 0;
    put32(h + 24, g_wav_rate);
    put32(h + 28, g_wav_rate * 4);
    h[32] = 4, h[33] = 0, h[34] = 16, h[35] = 0;
    memcpy(h + 36, "data", 4);
    put32(h + 40, g_wav_bytes);
    fseek(g_wav, 0, SEEK_SET);
    fwrite(h, 44, 1, g_wav);
    fseek(g_wav, 0, SEEK_END);
}

/* the files open at their first use (after the options) */
static void open_files(void) {
    if (g_wav_path != NULL && g_wav == NULL) {
        g_wav = fopen(g_wav_path, "wb");
        if (g_wav == NULL) host_fatal("can't write %s", g_wav_path);
        g_wav_rate = 22050;
        wav_header();
    }
    if (g_cap_path != NULL && g_cap == NULL) {
        g_cap = fopen(g_cap_path, "wb");
        if (g_cap == NULL) host_fatal("can't write %s", g_cap_path);
    }
}

int port_audio_host_flags(void) {
    int f = 0;
    if (g_no_asp) return PORT_AUDIO_NO_ASP;
    open_files();
    if (g_cap != NULL) f |= PORT_AUDIO_CAPTURE;
    if (g_wav != NULL || g_live_on) f |= PORT_AUDIO_STREAM;
    return f;
}

void port_audio_cap_write(const void *p, unsigned n) {
    if (g_cap != NULL && n != 0 && fwrite(p, n, 1, g_cap) != 1) host_fatal("can't write %s", g_cap_path);
}

void port_audio_cap_end(void) {
    if (g_cap == NULL) return;
    g_cap_n++;
    fflush(g_cap);
    if (g_cap_max != 0 && g_cap_n >= g_cap_max) {
        fclose(g_cap);
        g_cap = NULL;
        g_cap_path = NULL; /* (not opened again) */
        host_log("audio: %u tasks captured\n", g_cap_n);
    }
}

void port_audio_host_ai(const unsigned char *be, unsigned bytes, unsigned rate) {
    unsigned frames = bytes / 4, i;
    if (frames == 0) return;
    if (frames * 2 > g_buf_cap) {
        short *b = realloc(g_buf, frames * 2 * sizeof *b);
        if (b == NULL) return;
        g_buf = b;
        g_buf_cap = frames * 2;
    }
    /* the AI plays big-endian 16-bit L,R pairs */
    for (i = 0; i < frames * 2; i++) g_buf[i] = (short) ((be[i * 2] << 8) | be[i * 2 + 1]);
    if (g_wav != NULL) {
        if (g_wav_bytes == 0) g_wav_rate = rate;
        fwrite(g_buf, 4, frames, g_wav);
        g_wav_bytes += frames * 4;
        wav_header();
        fflush(g_wav);
    }
    if (g_live_on && host_live != NULL && host_live->audio != NULL) host_live->audio(g_buf, frames, rate);
}

void port_audio_host_log(const char *what, unsigned a, unsigned b) {
    host_log("audio: %s %08X %08X\n", what, a, b);
}
