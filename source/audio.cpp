#include "audio.h"
#include "log.h"
#include <3ds.h>
#include <cmath>
#include <cstring>
#include <mpg123.h>

namespace audio {
constexpr size_t MAX_PCM = 6 * 1024 * 1024;  // environ 2 min à 24 kHz
constexpr int CSND_CHN = 8;
static enum { None, Ndsp, Csnd } s_out = None;
static s16* s_pcm = nullptr;
static ndspWaveBuf s_wave;
static u64 s_end = 0;
static float s_volume = 0.8f;
static volatile bool s_voice = false;
static int s_ring = 0, s_mode = 0;
void setRing(int i) { s_ring = i; }
static void spread(int chn, float v)  // surround : une partie du son passe par les voies arrière simulées par le DSP
{
    const float back = s_mode == 1 ? v * 0.75f : 0;
    float mix[12] = {v, v, back, back};
    ndspChnSetMix(chn, mix);
}
static void outputMode() { ndspSetOutputMode(s_mode == 1 ? NDSP_OUTPUT_SURROUND : s_mode == 2 ? NDSP_OUTPUT_MONO : NDSP_OUTPUT_STEREO); }
static LightLock s_lock;  // play() vient du thread réseau, stop() et playing() de l'interface

bool init()
{
    LightLock_Init(&s_lock);
    mpg123_init();
    Result n = ndspInit(), c = 0;
    if (R_SUCCEEDED(n)) s_out = Ndsp;
    else if (R_SUCCEEDED(c = csndInit())) s_out = Csnd;
    LOG("audio: ndsp 0x%08lX, csnd 0x%08lX, sortie %d", (unsigned long)n, (unsigned long)c, s_out);
    return s_out != None;
}

static void stopLocked()
{
    if (!s_pcm) return;
    if (s_out == Ndsp) {
        ndspChnWaveBufClear(0);
        svcSleepThread(10000000);  // le DSP finit son bloc avant qu'on libère la mémoire
    } else {
        CSND_SetPlayState(CSND_CHN, 0);
        csndExecCmds(true);
    }
    linearFree(s_pcm);
    s_pcm = nullptr;
    s_end = 0;
}

void stop()
{
    LightLock_Lock(&s_lock);
    stopLocked();
    LightLock_Unlock(&s_lock);
}

bool speaking() { return s_voice && s_end > osGetTime(); }
bool playing() { return s_end > osGetTime(); }

void shutdown()
{
    stop();
    if (s_out == Ndsp) ndspExit();
    if (s_out == Csnd) csndExit();
    mpg123_exit();
    s_out = None;
}

static bool decode(const std::string& mp3, std::string& pcm, long& rate)
{
    int e = 0;
    mpg123_handle* m = mpg123_new(nullptr, &e);
    if (!m) return false;
    mpg123_param(m, MPG123_ADD_FLAGS, MPG123_FORCE_MONO | MPG123_QUIET, 0);
    if (rate) mpg123_param(m, MPG123_FORCE_RATE, rate, 0);  // même fréquence pour toutes les phrases
    mpg123_open_feed(m);
    static unsigned char buf[16384];
    size_t got = 0, before = pcm.size();
    int r = mpg123_decode(m, (const unsigned char*)mp3.data(), mp3.size(), buf, sizeof(buf), &got);
    while (r == MPG123_OK || r == MPG123_NEW_FORMAT) {
        if (r == MPG123_NEW_FORMAT) {
            int ch, enc;
            mpg123_getformat(m, &rate, &ch, &enc);
        }
        if (pcm.size() + got > MAX_PCM) break;
        pcm.append((const char*)buf, got);
        r = mpg123_decode(m, nullptr, 0, buf, sizeof(buf), &got);
    }
    if (r == MPG123_NEED_MORE && pcm.size() + got <= MAX_PCM) pcm.append((const char*)buf, got);
    if (r == MPG123_ERR) LOG("audio: mp3 %s", mpg123_strerror(m));
    mpg123_delete(m);
    return pcm.size() > before;
}

static bool output(const std::string& pcm, long rate)
{
    if (pcm.empty() || rate <= 0 || s_out == None) return false;
    LightLock_Lock(&s_lock);
    stopLocked();
    s_pcm = (s16*)linearAlloc(pcm.size());
    bool ok = s_pcm != nullptr;
    if (ok) {
        memcpy(s_pcm, pcm.data(), pcm.size());
        DSP_FlushDataCache(s_pcm, pcm.size());
        if (s_out == Ndsp) {
            audio::outputMode();
            ndspChnReset(0);
            ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
            ndspChnSetRate(0, rate);
            ndspChnSetFormat(0, NDSP_FORMAT_MONO_PCM16);
            spread(0, s_volume);
            memset(&s_wave, 0, sizeof(s_wave));
            s_wave.data_vaddr = s_pcm;
            s_wave.nsamples = pcm.size() / 2;
            ndspChnWaveBufAdd(0, &s_wave);
        } else {
            GSPGPU_FlushDataCache(s_pcm, pcm.size());
            ok = R_SUCCEEDED(csndPlaySound(CSND_CHN, SOUND_ONE_SHOT | SOUND_FORMAT_16BIT, rate, s_volume, 0.0f, s_pcm, s_pcm, pcm.size()));
        }
        s_end = osGetTime() + pcm.size() / 2 * 1000ULL / rate;
    }
    LightLock_Unlock(&s_lock);
    return ok;
}

bool play(const std::vector<std::string>& mp3)
{
    std::string pcm;
    long rate = 0;
    for (auto& x : mp3) decode(x, pcm, rate);
    LOG("audio: %u octets a %ld Hz", (unsigned)pcm.size(), rate);
    s_voice = true;
    return output(pcm, rate);
}

void setVolume(float v)
{
    LightLock_Lock(&s_lock);
    s_volume = v;
    if (s_out == Ndsp) spread(0, v);
    LightLock_Unlock(&s_lock);
}

void sound(Sound s)
{
    if (playing()) return;
    // Fréquence et durée en ms. L'alarme laisse un long silence, pour entendre « Alexa, stop ».
    const Tone& T = tone(s, s_ring);
    constexpr int RATE = 16000;
    std::string pcm;
    for (int k = 0; k < 4; k++) {
        const int f = T.f[k], n = RATE * T.ms[k] / 1000;
        for (int i = 0; i < n; i++) {
            float env = fminf(1, fminf(i / 80.0f, (n - i) / 400.0f));  // pas de claquement
            s16 v = f ? (s16)(sinf(6.2831853f * f * i / RATE) * env * (s == Alarm ? 14000 : 6000)) : 0;
            pcm.append((const char*)&v, 2);
        }
    }
    s_voice = false;
    const float user = s_volume;
    if (s == Alarm) setVolume(fmaxf(user, 0.35f));  // une alarme reste audible même si le volume est à zéro
    output(pcm, RATE);
    if (s == Alarm) s_volume = user;                // le son en cours garde son volume
}
} // namespace audio

// ---------------------------------------------------------------- Musique : file de petits tampons sur le canal NDSP 1
namespace sink {
constexpr int CHN = 1, BUFS = 12, FRAMES = 4096;
static s16* s_mem = nullptr;
static ndspWaveBuf s_wb[BUFS];
static int s_cur = 0, s_fill = 0, s_rate = 0, s_ch = 0;
static float s_vol = 0.8f;

bool ready() { return audio::s_out == audio::Ndsp; }
int channels() { return 2; }

static void applyVolume()
{
    audio::spread(CHN, s_vol);
}

static bool setup(int rate, int ch)
{
    if (!s_mem) s_mem = (s16*)linearAlloc(BUFS * FRAMES * 2 * sizeof(s16));
    if (!s_mem) return false;
    ndspChnWaveBufClear(CHN);
    svcSleepThread(10000000);
    audio::outputMode();
    ndspChnReset(CHN);
    ndspChnSetInterp(CHN, NDSP_INTERP_LINEAR);
    ndspChnSetRate(CHN, rate);
    ndspChnSetFormat(CHN, ch == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
    applyVolume();
    memset(s_wb, 0, sizeof(s_wb));
    for (int i = 0; i < BUFS; i++) s_wb[i].data_vaddr = s_mem + i * FRAMES * 2;
    s_cur = s_fill = 0;
    s_rate = rate;
    s_ch = ch;
    return true;
}

bool write(const short* pcm, int frames, int rate, int ch)
{
    if (!ready() || frames > FRAMES) return true;  // pas de sortie : le son est ignoré
    if ((rate != s_rate || ch != s_ch) && !setup(rate, ch)) return true;
    if (s_fill + frames > FRAMES) {  // tampon plein : on l'envoie au DSP
        ndspWaveBuf& w = s_wb[s_cur];
        w.nsamples = s_fill;
        DSP_FlushDataCache(w.data_vaddr, s_fill * ch * 2);
        ndspChnWaveBufAdd(CHN, &w);
        s_cur = (s_cur + 1) % BUFS;
        s_fill = 0;
    }
    ndspWaveBuf& w = s_wb[s_cur];
    if (w.status == NDSP_WBUF_QUEUED || w.status == NDSP_WBUF_PLAYING) return false;
    memcpy((s16*)w.data_vaddr + s_fill * ch, pcm, frames * ch * 2);
    s_fill += frames;
    return true;
}

int bufferedMs()
{
    if (!s_rate) return 0;
    int n = 0;
    for (auto& w : s_wb) {
        if (w.status == NDSP_WBUF_QUEUED) n += w.nsamples;
        else if (w.status == NDSP_WBUF_PLAYING) n += w.nsamples - ndspChnGetSamplePos(CHN);
    }
    return n < 0 ? 0 : (int)(n * 1000LL / s_rate);
}
void pause(bool on)
{
    if (ready()) ndspChnSetPaused(CHN, on);
}
void reset()
{
    if (!ready() || !s_rate) return;
    ndspChnWaveBufClear(CHN);
    ndspChnSetPaused(CHN, false);
    s_rate = s_ch = 0;
}
} // namespace sink

void audio::setMusicVolume(float v)
{
    if (s_out != Ndsp || v == sink::s_vol) return;
    sink::s_vol = v;
    sink::applyVolume();
}
void audio::setMode(int m)
{
    s_mode = m;
    if (s_out != Ndsp) return;
    outputMode();
    spread(0, s_volume);
    sink::applyVolume();
}
