// Test sur PC du vrai code réseau, avec tests/mock_amazon.pl à la place d'Amazon.
#include "../source/amazon.h"
#include "../source/avs.h"
#include "../source/ear.h"
#include "../source/log.h"
#include "../source/net.h"
#include "../source/platform.h"
#include "../source/util.h"
#include "../source/weblink.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
namespace platform {
bool randomBytes(void* o, size_t n) { FILE* f = fopen("/dev/urandom", "rb"); bool k = fread(o, 1, n, f) == n; fclose(f); return k; }
void sleepMs(int) { usleep(50000); }
long long nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string localIp() { return "127.0.0.1"; }
Mutex::Mutex() : m_(nullptr) {} Mutex::~Mutex() {} void Mutex::lock() {} void Mutex::unlock() {}
}
static int fails = 0;
#define CHECK(c) do { bool ok_ = (c); printf("%s  %s\n", ok_ ? "ok   " : "ECHEC", #c); fails += !ok_; } while (0)
// Vrai enregistrement de « Alexa », puis une fausse phrase, puis le silence.
static void earTest()
{
    std::vector<int16_t> w; FILE* f = fopen("alexa_test.wav", "rb"); fseek(f, 44, SEEK_SET); int16_t s;
    while (fread(&s, 2, 1, f) == 1) w.push_back(s);
    fclose(f);
    std::vector<int16_t> x(32000);
    x.insert(x.end(), w.begin(), w.end());
    x.insert(x.end(), 6400, 0);
    for (int i = 0; i < 24000; i++) x.push_back((i / 40 % 2 ? 1 : -1) * 3000);
    x.insert(x.end(), 48000, 0);
    Ear e; e.wakeOn = true;
    int woke = 0, done = 0, silent = 0; size_t at = 0; std::string said;
    for (size_t i = 0; i + 240 <= x.size(); i += 240) {
        Ear::Event v = e.feed(&x[i], 240);
        if (v == Ear::Woke) { woke++; at = i; e.begin(true); }
        if (v == Ear::Done) { done++; said = e.take(); }
        if (v == Ear::Silent) silent++;
    }
    CHECK(woke == 1); CHECK(done == 1); CHECK(silent == 0);
    printf("       reconnu %d ms apres le debut du mot, phrase de %d ms\n", (int)(at / 16) - 2000, (int)(said.size() / 32));
    CHECK(said.size() > 32 * 2000 && said.size() < 32 * 4000);
    Ear q; q.begin(false); std::vector<int16_t> z(240); silent = 0;
    for (int i = 0; i < 400; i++) silent += q.feed(z.data(), 240) == Ear::Silent;
    CHECK(silent == 1);
    Ear m; m.wakeOn = m.muted = true; woke = 0;
    for (size_t i = 0; i + 240 <= x.size(); i += 240) woke += m.feed(&x[i], 240) == Ear::Woke;
    CHECK(woke == 0);
}
int main()
{
    logx::init(); net::init();
    CHECK(toHex((const unsigned char*)sha256("abc").data(), 32, false) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(base64Url("\xfb\xff\xfe!") == "-__-IQ");
    CHECK(normalizeCommand(" Alexa, Éteins la LUMIÈRE. ") == "éteins la lumière");
    CHECK(normalizeCommand("Alexandre") == "alexandre");
    CHECK(normalizeCommand("alexa") == "");
    std::string err;
    {
        Amazon az; az.load(); CHECK(!az.linked());
        std::atomic<bool> cancel{false};
        CHECK(weblink::run(az, cancel, err) == weblink::Result::Linked);   // piloté par curl dans run.sh
        CHECK(az.cfg.amazonPage == "amazon.fr"); CHECK(az.cfg.sttKey == "cle123");
    }
    Amazon az; az.load();
    CHECK(az.linked()); CHECK(az.cfg.refreshToken == "Atnr|re+fresh");
    CHECK(az.connect(err)); CHECK(az.devices.size() == 2 && az.devices[0].name == "Echo Salon" && az.devices[0].speaker);
    if (az.devices.empty()) { printf("%s\n", err.c_str()); return 1; }
    std::string t;
    CHECK(az.transcribe("RIFFxxxx", t, err)); t = normalizeCommand(t); CHECK(t == "éteins la lumière");
    CHECK(az.sendCommand(az.devices[0], t, err)); CHECK(err.empty());
    std::string a = az.readAnswer(az.devices[0], t); CHECK(a == "Il est midi.");
    // Dialogue direct
    CHECK(avs::captionText("WEBVTT\n\n1\n00:00 --> 00:01\nIl fait\n20 degrés.\n") == "Il fait 20 degrés.");
    std::vector<avs::Alert> al; int vol = 60;
    avs::Reply r;
    CHECK(avs::ask(az, t, "", al, vol, r, err)); CHECK(r.text == "Il est midi."); CHECK(r.mp3.size() == 1 && r.mp3[0] == std::string("MP3\r\n\0DATA", 10));
    r = avs::Reply();
    CHECK(avs::ask(az, "", "PCM0123", al, vol, r, err)); CHECK(r.text == "Deuxième réponse."); CHECK(r.mp3.size() == 1);
    CHECK(r.expectSpeech); CHECK(vol == 35);
    CHECK(al.size() == 1 && al[0].type == "TIMER"); long long left = al.empty() ? 0 : al[0].dueMs - platform::nowMs(); CHECK(left > 290000 && left < 301000);
    CHECK(r.card.kind == Card::Weather && r.card.now == "6°" && r.card.high == "9°" && r.card.low == "3" && r.card.image == "https://i/sombre.png");
    CHECK(r.card.days.size() == 1 && r.card.days[0].name == "Jeu" && r.card.days[0].image == "https://i/j.png");
    CHECK(r.playing.any && r.playing.title == "Morceau" && r.playing.sub == "Artiste - Album" && r.playing.lengthMs == 200000);
    CHECK(r.plays.size() == 2 && r.plays[0].offsetMs == 1500 && !r.plays[0].enqueue && r.plays[1].enqueue);
    if (r.plays.size() == 2) { FILE* f = fopen(r.plays[1].url.c_str(), "rb"); CHECK(f != nullptr); if (f) fclose(f); }
    avs::setPlayer("jeton1", 4200, "PLAYING"); r = avs::Reply();
    CHECK(avs::event(az, "AudioPlayer", "PlaybackNearlyFinished", "{\"token\":\"jeton1\",\"offsetInMilliseconds\":4200}", al, vol, r, err));
    CHECK(r.plays.size() == 1 && r.plays[0].replaceQueue && r.plays[0].url == "https://flux/3.mp3");
    CHECK(jsonEscape("a\"b\\c\n") == "a\\\"b\\\\c");
    CHECK(isoToMs("2026-12-23T18:00:00+0000") == 1798048800000LL); CHECK(isoToMs("2026-12-23T19:00:00+01:00") == 1798048800000LL); CHECK(isoToMs("x") == 0);
    CHECK(pcmToWav("abcd", 16000).size() == 48);
    avs::shutdown();
    earTest();
    printf("%d echec(s)\n", fails); logx::shutdown(); net::shutdown(); return fails != 0;
}
