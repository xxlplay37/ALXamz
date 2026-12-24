#include "mic.h"
#include "log.h"
#include <3ds.h>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

namespace mic {
constexpr u32 BUF_SIZE = 0x30000;  // environ 6 s, en boucle
constexpr u32 RATE = 16364;        // fréquence réelle du mode 16360
static u8* s_buf = nullptr;
static bool s_ready = false, s_wake = false, s_sampling = false;
static volatile bool s_quit = false;
static Thread s_thread = nullptr;
static LightLock s_lock;
static Ear* s_ear = nullptr;
static Ear::Event s_event = Ear::None;

static void listen(void*)
{
    static s16 raw[2048], out[2048];
    u32 pos = 0, frac = 0;  // frac : position de rééchantillonnage, en 1/16000 d'échantillon
    s16 prev = 0;
    u64 busy = 0, heard = 0;
    bool measured = false;
    while (!s_quit) {
        LightLock_Lock(&s_lock);
        bool want = s_wake || s_ear->recording();
        LightLock_Unlock(&s_lock);
        if (want != s_sampling) {
            if (want) {
                Result rc = MICU_StartSampling(MICU_ENCODING_PCM16_SIGNED, MICU_SAMPLE_RATE_16360, 0, micGetSampleDataSize(), true);
                if (R_FAILED(rc)) {
                    LOG("mic: start 0x%08lX", (unsigned long)rc);
                    svcSleepThread(1000000000LL);
                    continue;
                }
                pos = 0;
                svcSleepThread(30000000);
            } else
                MICU_StopSampling();
            s_sampling = want;
        }
        svcSleepThread(15000000);
        if (!s_sampling) continue;

        const u32 size = micGetSampleDataSize() & ~1u;
        u32 end = micGetLastSampleOffset() & ~1u;
        if (end >= size) continue;
        while (pos != end) {
            u32 n = ((end > pos ? end : size) - pos) / 2;
            if (n > 2000) n = 2000;
            memcpy(raw, s_buf + pos, n * 2);
            pos += n * 2;
            if (pos >= size) pos = 0;
            int m = 0;  // 16364 Hz -> 16000 Hz, interpolation linéaire
            for (u32 i = 0; i < n; i++) {
                while (frac < 16000) {
                    out[m++] = prev + (s32)(raw[i] - prev) * (s32)frac / 16000;
                    frac += RATE;
                }
                frac -= 16000;
                prev = raw[i];
            }
            u64 t = svcGetSystemTick();
            LightLock_Lock(&s_lock);
            Ear::Event e = s_ear->feed(out, m);
            if (e != Ear::None) s_event = e;
            LightLock_Unlock(&s_lock);
            busy += svcGetSystemTick() - t;
            heard += m;
        }
        if (!measured && heard > 16000 * 10) {
            measured = true;
            LOG("mic: ecoute, charge %.1f %%", busy * 100.0 / SYSCLOCK_ARM11 / (heard / 16000.0));
        }
    }
    if (s_sampling) MICU_StopSampling();
}

bool init()
{
    LightLock_Init(&s_lock);
    s_ear = new Ear;
    s_buf = (u8*)memalign(0x1000, BUF_SIZE);
    Result rc = s_buf ? micInit(s_buf, BUF_SIZE) : -1;
    if (R_FAILED(rc)) {
        LOG("mic: init 0x%08lX", (unsigned long)rc);
        return false;
    }
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // Un peu plus prioritaire que l'affichage : le travail est très court, mais il ne doit pas prendre de retard.
    s_thread = threadCreate(listen, nullptr, 32 * 1024, prio - 1, -2, false);
    return s_ready = s_thread != nullptr;
}

void shutdown()
{
    s_quit = true;
    if (s_thread) {
        threadJoin(s_thread, U64_MAX);
        threadFree(s_thread);
    }
    if (s_buf) micExit();
    free(s_buf);
    delete s_ear;
    s_ear = nullptr;
    s_buf = nullptr;
    s_ready = false;
}

struct Guard {
    Guard() { LightLock_Lock(&s_lock); }
    ~Guard() { LightLock_Unlock(&s_lock); }
};

void configure(bool wake, float threshold)
{
    Guard g;
    s_wake = s_ear->wakeOn = wake;
    s_ear->wake.setThreshold(threshold);
}
void mute(bool on)
{
    Guard g;
    if (s_ear->muted && !on) s_ear->wake.reset();
    s_ear->muted = on;
}
bool begin(bool preroll, int patience)
{
    if (!s_ready) return false;
    Guard g;
    s_event = Ear::None;
    s_ear->begin(preroll, patience);
    return true;
}
void finish() { Guard g; s_ear->finish(); }
void cancel() { Guard g; s_ear->cancel(); s_event = Ear::None; }
Ear::Event poll()
{
    Guard g;
    Ear::Event e = s_event;
    s_event = Ear::None;
    return e;
}
bool recording() { return s_ear && s_ear->recording(); }
float level() { return s_ear ? s_ear->level() : 0; }
std::string take() { Guard g; return s_ear->take(); }
} // namespace mic
