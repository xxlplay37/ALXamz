// Lit de vraies radios pendant quelques secondes. Usage : player_test url...
#include "../source/log.h"
#include "../source/player.h"
#include "../source/platform.h"
#include <chrono>
#include <cmath>
#include <string>
#include <cstdio>
#include <curl/curl.h>
#include <mutex>
#include <thread>
#include <unistd.h>
namespace platform {
bool randomBytes(void*, size_t) { return true; }
void sleepMs(int n) { usleep(n * 1000); }
long long nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string localIp() { return ""; }
Mutex::Mutex() : m_(new std::mutex) {} Mutex::~Mutex() { delete (std::mutex*)m_; }
void Mutex::lock() { ((std::mutex*)m_)->lock(); } void Mutex::unlock() { ((std::mutex*)m_)->unlock(); }
struct Thread { std::thread t; };
Thread* startThread(void (*f)(void*), size_t, bool) { return new Thread{std::thread(f, nullptr)}; }
void joinThread(Thread* t) { t->t.join(); delete t; }
}
static double energy; static long long frames; static int rate_, ch_; static long long t0;
namespace sink {   // sortie simulée : 700 ms de tampon, vidé en temps réel
bool ready() { return true; }
int channels() { return 2; }
int bufferedMs() { if (!rate_) return 0; long long b = frames * 1000 / rate_ - (platform::nowMs() - t0); return b < 0 ? 0 : b; }
bool write(const short* p, int n, int rate, int ch) { if (!rate_) { t0 = platform::nowMs(); rate_ = rate; ch_ = ch; } if (bufferedMs() > 700) return false; for (int i = 0; i < n * ch; i++) energy += (double)p[i] * p[i]; frames += n; return true; }
void pause(bool) {} void reset() { frames = 0; rate_ = 0; energy = 0; }
}
static int seekTest(const char* url)
{
    player::Track t; t.url = url; player::play(t); int bad = 0; usleep(4000000);
    player::Info f = player::info(); printf("%s duree %lld s, deplacable %d, etiquette '%s' / '%s'\n", url, f.lenMs / 1000, f.seekable, f.tagTitle.c_str(), f.tagArtist.c_str());
    for (long long to : {60000LL, 10000LL}) { player::seek(to); usleep(4000000); f = player::info(); bool ok = f.state == player::Playing && f.posMs > to && f.posMs < to + 6000; bad += !ok; printf("%s position demandee %lld, obtenue %lld\n", ok ? "ok   " : "ECHEC", to, f.posMs); }
    return bad;
}
int main(int c, char** a)
{
    if (c > 2 && std::string(a[1]) == "--seek") { logx::init(); curl_global_init(CURL_GLOBAL_DEFAULT); player::init(); int b = 0; for (int i = 2; i < c; i++) b += seekTest(a[i]); player::shutdown(); return b; }
    logx::init(); curl_global_init(CURL_GLOBAL_DEFAULT); player::init(); int bad = 0;
    for (int i = 1; i < c; i++) {
        player::Track t; t.url = a[i]; if (t.url.compare(0, 6, "synth:") == 0) t.origin = player::Ambience; player::play(t); usleep(6500000);
        player::Info f = player::info(); player::Event e; std::string ev; while (player::poll(e)) ev += std::to_string(e.kind) + (e.message.empty() ? "" : "(" + e.message + ")") + " ";
        double rms = frames ? std::sqrt(energy / (frames * (ch_ ? ch_ : 1))) : 0; bool ok = f.state == player::Playing && f.posMs > 1500; bad += !ok;
        printf("%s %-58s %d Hz x%d, position %lld ms, volume moyen %.0f, titre '%s', evenements %s\n", ok ? "ok   " : "ECHEC", a[i], rate_, ch_, f.posMs, rms, f.live.c_str(), ev.c_str());
    }
    player::shutdown(); return bad;
}
