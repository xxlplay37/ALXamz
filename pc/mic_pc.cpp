// Micro du PC : même fonctionnement que mic.cpp sur la 3DS. SDL fournit directement du 16 kHz.
#include "mic.h"
#include "log.h"
#include "window.h"
#include <SDL.h>
#include <mutex>

namespace mic {
static SDL_AudioDeviceID s_dev = 0;
static std::mutex s_mutex;
static Ear s_ear;
static Ear::Event s_event = Ear::None;
static bool s_wake = false, s_open = false;

static void heard(void*, Uint8* d, int n)
{
    std::lock_guard<std::mutex> g(s_mutex);
    Ear::Event e = s_ear.feed((const int16_t*)d, n / 2);
    if (e != Ear::None) s_event = e;
}
bool init()
{
    SDL_AudioSpec want = {}, got;
    want.freq = 16000;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    want.callback = heard;
    const std::string name = pcapp::micName();
    s_dev = SDL_OpenAudioDevice(name.empty() ? nullptr : name.c_str(), 1, &want, &got, 0);
    if (!s_dev && !name.empty()) s_dev = SDL_OpenAudioDevice(nullptr, 1, &want, &got, 0);  // micro débranché
    LOG("mic: PC %s", s_dev ? "pret" : SDL_GetError());
    s_open = false;
    return s_dev != 0;
}
void shutdown()
{
    if (s_dev) SDL_CloseAudioDevice(s_dev);
    s_dev = 0;
}
// Le micro n'est ouvert que s'il sert : le voyant de Windows reste éteint sinon.
static void update()
{
    const bool want = s_wake || recording();
    if (s_dev && want != s_open) SDL_PauseAudioDevice(s_dev, (s_open = want) ? 0 : 1);
}
void configure(bool wake, float t)
{
    {
        std::lock_guard<std::mutex> g(s_mutex);
        s_wake = s_ear.wakeOn = wake;
        s_ear.wake.setThreshold(t);
    }
    update();
}
void mute(bool on)
{
    std::lock_guard<std::mutex> g(s_mutex);
    if (s_ear.muted && !on) s_ear.wake.reset();
    s_ear.muted = on;
}
bool begin(bool preroll, int patience)
{
    if (!s_dev) return false;
    {
        std::lock_guard<std::mutex> g(s_mutex);
        s_event = Ear::None;
        s_ear.begin(preroll, patience);
    }
    update();
    return true;
}
void finish() { std::lock_guard<std::mutex> g(s_mutex); s_ear.finish(); }
void cancel() { std::lock_guard<std::mutex> g(s_mutex); s_ear.cancel(); s_event = Ear::None; }
Ear::Event poll()
{
    std::lock_guard<std::mutex> g(s_mutex);
    Ear::Event e = s_event;
    s_event = Ear::None;
    return e;
}
bool recording() { std::lock_guard<std::mutex> g(s_mutex); return s_ear.recording(); }
float level() { std::lock_guard<std::mutex> g(s_mutex); return s_ear.level(); }
std::string take() { std::lock_guard<std::mutex> g(s_mutex); return s_ear.take(); }
} // namespace mic
