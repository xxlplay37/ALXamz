// Son de la version PC : une sortie SDL, où se mélangent la voix d'Alexa (ou un petit son) et la musique.
#include "audio.h"
#include "log.h"
#include "minimp3.h"
#include "surround.h"
#include <SDL.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

namespace {
constexpr int OUT = 48000;
SDL_AudioDeviceID s_dev = 0;
std::mutex s_mutex;  // protège les deux sources
std::vector<short> s_voice;  // mono, déjà à 48 kHz
size_t s_voiceAt = 0;
bool s_isVoice = false;
SDL_AudioStream* s_music = nullptr;  // stéréo 48 kHz
int s_rate = 0, s_ch = 0;
std::atomic<int> s_ring{0}, s_mode{0};
Surround s_surround;  // utilisé par mix() seulement
std::atomic<bool> s_pause{false};
std::atomic<float> s_volume{0.8f}, s_alarmVolume{0}, s_musicVolume{0.8f};

void mix(void*, Uint8* out, int bytes)
{
    static std::vector<short> m;
    static std::vector<float> x;
    short* o = (short*)out;
    const int n = bytes / 4;
    m.assign(n * 2, 0);
    std::lock_guard<std::mutex> g(s_mutex);
    if (s_music && !s_pause) SDL_AudioStreamGet(s_music, m.data(), bytes);
    x.resize(n * 2);
    for (int i = 0; i < n * 2; i++) x[i] = m[i] / 32768.0f;
    s_surround.set(s_mode);
    s_surround.run(x.data(), n);
    const float mv = s_musicVolume, vv = std::max(s_volume.load(), s_alarmVolume.load());
    for (int i = 0; i < n; i++) {
        const float v = s_voiceAt < s_voice.size() ? s_voice[s_voiceAt++] * vv : 0;
        for (int c = 0; c < 2; c++) o[i * 2 + c] = (short)std::max(-32768.0f, std::min(32767.0f, x[i * 2 + c] * 32768.0f * mv + v));
    }
}

std::vector<short> resample(const std::vector<short>& in, int rate)
{
    std::vector<short> o((size_t)((unsigned long long)in.size() * OUT / rate));
    for (size_t i = 0; i < o.size(); i++) {
        const double x = (double)i * rate / OUT;
        const size_t k = (size_t)x;
        const short a = in[k], b = k + 1 < in.size() ? in[k + 1] : a;
        o[i] = (short)(a + (b - a) * (x - k));
    }
    return o;
}
void setVoice(std::vector<short>&& pcm, bool voice, float alarm)
{
    std::lock_guard<std::mutex> g(s_mutex);
    s_voice.swap(pcm);
    s_voiceAt = 0;
    s_isVoice = voice;
    s_alarmVolume = alarm;
}
} // namespace

namespace audio {
bool init()
{
    SDL_AudioSpec want = {}, got;
    want.freq = OUT;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = mix;
    s_dev = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);
    LOG("audio: sortie PC %s", s_dev ? "ouverte" : SDL_GetError());
    if (s_dev) SDL_PauseAudioDevice(s_dev, 0);
    return s_dev != 0;
}
void shutdown()
{
    if (s_dev) SDL_CloseAudioDevice(s_dev);
    s_dev = 0;
    if (s_music) SDL_FreeAudioStream(s_music);
    s_music = nullptr;
}
bool playing()
{
    std::lock_guard<std::mutex> g(s_mutex);
    return s_voiceAt < s_voice.size();
}
bool speaking() { return s_isVoice && playing(); }
void setRing(int i) { s_ring = i; }
void setMode(int m) { s_mode = m; }
void stop() { setVoice({}, false, 0); }
void setVolume(float v) { s_volume = v; }
void setMusicVolume(float v) { s_musicVolume = v; }

bool play(const std::vector<std::string>& mp3)
{
    std::vector<short> all;
    for (auto& d : mp3) {
        mp3dec_t m;
        mp3dec_init(&m);
        mp3dec_frame_info_t f;
        short pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
        std::vector<short> one;
        int rate = 0;
        for (size_t p = 0; p < d.size();) {
            const int n = mp3dec_decode_frame(&m, (const uint8_t*)d.data() + p, (int)(d.size() - p), pcm, &f);
            if (!f.frame_bytes) break;
            p += f.frame_bytes;
            if (!n) continue;
            rate = f.hz;
            for (int i = 0; i < n; i++) one.push_back(f.channels == 2 ? (short)((pcm[i * 2] + pcm[i * 2 + 1]) / 2) : pcm[i]);
        }
        if (rate) {
            one = resample(one, rate);
            all.insert(all.end(), one.begin(), one.end());
        }
    }
    LOG("audio: %u echantillons", (unsigned)all.size());
    if (all.empty() || !s_dev) return false;
    setVoice(std::move(all), true, 0);
    return true;
}

void sound(Sound s)
{
    if (playing() || !s_dev) return;
    const Tone& T = tone(s, s_ring);
    std::vector<short> pcm;
    for (int k = 0; k < 4; k++) {
        const int f = T.f[k], n = OUT * T.ms[k] / 1000;
        for (int i = 0; i < n; i++) {
            const float env = std::min(1.0f, std::min(i / 240.0f, (n - i) / 1200.0f));
            pcm.push_back(f ? (short)(std::sin(6.2831853f * f * i / OUT) * env * (s == Alarm ? 14000 : 6000)) : 0);
        }
    }
    setVoice(std::move(pcm), false, s == Alarm ? 0.35f : 0);
}
} // namespace audio

namespace sink {
bool ready() { return s_dev != 0; }
int bufferedMs()
{
    std::lock_guard<std::mutex> g(s_mutex);
    return s_music ? SDL_AudioStreamAvailable(s_music) / 4 * 1000 / OUT : 0;
}
bool write(const short* pcm, int frames, int rate, int ch)
{
    if (bufferedMs() > 800) return false;
    std::lock_guard<std::mutex> g(s_mutex);
    if (!s_music || rate != s_rate || ch != s_ch) {
        if (s_music) SDL_FreeAudioStream(s_music);
        s_music = SDL_NewAudioStream(AUDIO_S16SYS, ch, rate, AUDIO_S16SYS, 2, OUT);
        s_rate = rate;
        s_ch = ch;
    }
    if (s_music) SDL_AudioStreamPut(s_music, pcm, frames * ch * 2);
    return true;
}
void pause(bool on) { s_pause = on; }
void reset()
{
    std::lock_guard<std::mutex> g(s_mutex);
    if (s_music) SDL_AudioStreamClear(s_music);
    s_pause = false;
}
} // namespace sink
