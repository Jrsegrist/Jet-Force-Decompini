/* jfg_live.dll's sound (stage 4, docs/port.md "Stage 4: audio"): the buffers
 * the game hands the AI (port/platform/audio_out.c) are queued to an SDL
 * audio device at the AI's rate (the rate the game set with
 * osAiSetFrequency).  The game makes them in virtual time, which the window's
 * pacing keeps on real time; a slight resampling (at most 0.5%) holds the
 * device queue near 60 ms against clock drift, and a queue that grew past
 * 0.3 s (a stall, a load, play-back) is dropped.  The exe gives the DLL
 * buffers only in a paced, shown window that saves no pictures
 * (port/platform/audio_hostio.c), so test runs stay silent.
 *
 * From the Blast Corps port's src/live/live_rt64.cpp, liveAudio
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author). */
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include <SDL.h>

#include "jfg_live.h"

#define JFG_EXPORT extern "C" __declspec(dllexport)

namespace {

SDL_AudioDeviceID g_dev;
unsigned g_rate, g_drops, g_resets;
bool g_failed;
double g_pos = -1.0; /* resampler position in the next buffer (-1: the previous buffer's last frame) */
int16_t g_prev[2];
std::vector<int16_t> g_out;

/* the exe's log is its standard output (unbuffered there too) */
void logf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    DWORD n;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), buf, DWORD(strlen(buf)), &n, nullptr);
}

bool openAudio(unsigned rate) {
    if (g_dev != 0 && rate == g_rate) return true;
    if (g_failed) return false;
    if (g_dev != 0) SDL_CloseAudioDevice(g_dev);
    if (!SDL_WasInit(SDL_INIT_AUDIO) && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        logf("live: no sound (SDL audio: %s)\n", SDL_GetError());
        g_failed = true;
        return false;
    }
    SDL_AudioSpec want = {}, have = {};
    want.freq = int(rate);
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 512;
    g_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (g_dev == 0) {
        logf("live: no sound (SDL_OpenAudioDevice: %s)\n", SDL_GetError());
        g_failed = true;
        return false;
    }
    g_rate = rate;
    SDL_PauseAudioDevice(g_dev, 0);
    logf("live: sound at %u Hz (%s)\n", rate, SDL_GetCurrentAudioDriver());
    return true;
}

} // namespace

JFG_EXPORT void jfg_live_audio(const short *lr, unsigned frames, unsigned rate) {
    if (frames == 0 || rate == 0 || !openAudio(rate)) return;
    const double target = rate * 0.060; /* queue length held near 60 ms */
    double queued = double(SDL_GetQueuedAudioSize(g_dev)) / 4.0;
    if (queued > rate * 0.3) { /* far behind real time (a stall): start over */
        SDL_ClearQueuedAudio(g_dev);
        g_resets++;
        queued = 0;
        if (g_resets == 1 || g_resets % 100 == 0) logf("live: sound queue dropped (%u times)\n", g_resets);
    }
    /* step through the input faster when the queue is long, slower when short */
    const double step = 1.0 + std::max(-0.005, std::min(0.005, (queued - target) / target * 0.005));
    g_out.clear();
    double p = g_pos;
    while (p < double(frames - 1)) {
        const long i = long(std::floor(p));
        const double f = p - double(i);
        for (int c = 0; c < 2; c++) {
            const double a = i < 0 ? g_prev[c] : lr[i * 2 + c];
            const double b = lr[(i + 1) * 2 + c];
            const double v = a + (b - a) * f;
            g_out.push_back(int16_t(std::max(-32768.0, std::min(32767.0, v))));
        }
        p += step;
    }
    g_pos = p - double(frames);
    g_prev[0] = lr[(frames - 1) * 2];
    g_prev[1] = lr[(frames - 1) * 2 + 1];
    if (!g_out.empty() && SDL_QueueAudio(g_dev, g_out.data(), Uint32(g_out.size() * 2)) != 0) g_drops++;
}
