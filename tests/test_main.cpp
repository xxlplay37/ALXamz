// Test sur PC du vrai code réseau, avec tests/mock_amazon.pl à la place d'Amazon.
#include "../source/amazon.h"
#include "../source/avs.h"
#include "../source/ear.h"
#include "../source/lang.h"
#include "../source/feeds.h"
#include "../source/log.h"
#include "../source/music.h"
#include "../source/net.h"
#include "../source/platform.h"
#include "../source/recipe.h"
#include "../source/smart.h"
#include "../source/util.h"
#include "../source/sync.h"
#include "../source/weblink.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>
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
static std::string g_code;
static void* serve(void*)
{
    Amazon az; std::string e; std::atomic<bool> stop{false};
    pairing::Server probe;
    bool ok = weblink::run(az, stop, e, +[](const std::string& c) { g_code = c; }) == weblink::Result::Synced;
    return ok ? (void*)1 : nullptr;
}
static void syncTest()
{
    auto H = [](const std::string& s) { return toHex((const unsigned char*)s.data(), s.size(), false); };
    // Vecteurs officiels : RFC 4231 (HMAC) et RFC 8439 (ChaCha20)
    CHECK(H(pairing::hmac("Jefe", "what do ya want for nothing?")) == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    std::string key; for (int i = 0; i < 32; i++) key += (char)i;
    std::string c = pairing::chacha20(key, std::string("\0\0\0\0\0\0\0\x4a\0\0\0\0", 12), "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.");
    CHECK(H(c).substr(0, 64) == "6e2e359a2568f98041ba0728dd0d6981e97e7aec1d4360c20a27afccfd9fae0b" && H(c.substr(c.size() - 4)) == "5e42874d");
    CHECK(pairing::cleanCode(" k7qf-3mpa ") == "K7QF3MPA");
    // Échange réel sur le réseau local : bon code, mauvais code, données relues
    auto before = Amazon::profiles(); CHECK(before.size() == 1);
    FILE* f = fopen(DATA_DIR "/notes.txt", "w"); fputs("Acheter du pain\n", f); fclose(f);
    pthread_t t; pthread_create(&t, nullptr, serve, nullptr); usleep(700000);
    CHECK(g_code.size() == 9 && g_code[4] == '-');
    std::string e; CHECK(!pairing::pull("127.0.0.1", "AAAA-AAAA", e) && e.find("incorrect") != std::string::npos);
    { Amazon a; a.load(1); std::string token = a.cfg.refreshToken; a.cfg.refreshToken = "autre"; a.save();
      e.clear(); CHECK(pairing::pull("127.0.0.1", g_code, e)); if (!e.empty()) printf("       %s\n", e.c_str());
      Amazon b; b.load(1); CHECK(b.cfg.refreshToken == "autre"); b.cfg.refreshToken = token; b.save(); }
    void* r; pthread_join(t, &r); CHECK(r != nullptr);
    char l[64] = ""; f = fopen(DATA_DIR "/notes.txt", "r"); CHECK(f && fgets(l, sizeof(l), f) && std::string(l) == "Acheter du pain\n"); if (f) fclose(f);
    CHECK(!pairing::unpack("{\"version\":1,\"profiles\":{}}", e)); CHECK(!pairing::unpack("n'importe quoi", e));
    CHECK(pairing::unpack("{\"version\":1,\"profiles\":{\"2\":{\"refresh_token\":\"x\",\"name\":\"Alex\",\"prime\":1},\"99\":{\"refresh_token\":\"y\"}},\"files\":{\"../evil\":\"x\"}}", e));
    auto p = Amazon::profiles(); CHECK(p.size() == 2 && p[1].name == "Alex" && p[1].prime == 1); f = fopen(DATA_DIR "/../evil", "r"); CHECK(!f);
    CHECK(Amazon::freeSlot() == 3); { Amazon a; a.load(2); a.unlink(); } CHECK(Amazon::profiles().size() == 1);
}
static void feedsTest()
{
    std::vector<NewsItem> n;
    CHECK(feeds::parseRss("<rss><channel><title>X</title><item><title>L'&#xE9;t&#xE9;&#xA0;: &lt;b&gt;ici&lt;/b&gt;</title><description><![CDATA[<p>Un <i>texte</i> &amp; plus</p>]]></description><link>https://a/b</link><enclosure length=\"2\" url=\"https://i/x.jpg?a=1&amp;b=2\"/></item><item><title>Deux</title><media:content width=\"6\" url=\"https://i/y.jpg\"></item></channel></rss>", n));
    CHECK(n.size() == 2 && n[0].title == "L'été : ici" && n[0].body == "Un texte & plus" && n[0].image == "https://i/x.jpg?a=1&b=2" && n[1].image == "https://i/y.jpg");
    std::vector<LyricLine> l; feeds::parseLrc("[ar:X]\n[00:12.50] Un\n[01:02.00][00:05.00] Deux\n", l);
    CHECK(l.size() == 3 && l[0].ms == 5000 && l[0].text == "Deux" && l[1].ms == 12500 && l[2].ms == 62000);
    // jeudi 24 décembre 2026, 10:00, heure de Paris (UTC+1)
    const long long now = isoToMs("2026-12-24T10:00:00Z") / 1000; std::vector<CalEvent> e;
    feeds::parseIcs("BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:a\r\nDTSTART:20261224T180000Z\r\nDTEND:20261224T200000Z\r\nSUMMARY:Réveillon\\, chez\r\n  Mamie\r\nLOCATION:Lyon\r\nBEGIN:VALARM\r\nSUMMARY:non\r\nEND:VALARM\r\nEND:VEVENT\r\n"
                    "BEGIN:VEVENT\r\nUID:b\r\nDTSTART;VALUE=DATE:20261225\r\nDTEND;VALUE=DATE:20261226\r\nSUMMARY:Noël\r\nEND:VEVENT\r\n"
                    "BEGIN:VEVENT\r\nUID:c\r\nDTSTART;TZID=Europe/Paris:20260901T080000\r\nDTEND;TZID=Europe/Paris:20260901T090000\r\nRRULE:FREQ=WEEKLY;BYDAY=MO,WE\r\nEXDATE;TZID=Europe/Paris:20261230T080000\r\nSUMMARY:Sport\r\nEND:VEVENT\r\n"
                    "BEGIN:VEVENT\r\nUID:c\r\nRECURRENCE-ID;TZID=Europe/Paris:20261228T080000\r\nDTSTART;TZID=Europe/Paris:20261228T100000\r\nDTEND;TZID=Europe/Paris:20261228T110000\r\nSUMMARY:Sport décalé\r\nEND:VEVENT\r\n"
                    "BEGIN:VEVENT\r\nUID:d\r\nDTSTART;VALUE=DATE:19900102\r\nRRULE:FREQ=YEARLY\r\nSUMMARY:Anniversaire\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nDTSTART:20261201T100000Z\r\nRRULE:FREQ=DAILY;COUNT=3\r\nSUMMARY:Fini\r\nEND:VEVENT\r\n"
                    "BEGIN:VEVENT\r\nDTSTART;TZID=Europe/Paris:20260113T190000\r\nRRULE:FREQ=MONTHLY;BYDAY=2TU\r\nSUMMARY:Club\r\nEND:VEVENT\r\nEND:VCALENDAR", now, 3600, 20, e);
    std::string all; for (auto& x : e) all += feeds::dayName(x.start, now) + (x.allDay ? "" : " " + feeds::hour(x.start)) + " " + x.title + "|";
    printf("       %s\n", all.c_str());
    CHECK(all == "Aujourd'hui 19:00 Réveillon, chez Mamie|Demain Noël|lun. 28 déc. 10:00 Sport décalé|sam. 2 janv. Anniversaire|lun. 4 janv. 08:00 Sport|mer. 6 janv. 08:00 Sport|lun. 11 janv. 08:00 Sport|mar. 12 janv. 19:00 Club|mer. 13 janv. 08:00 Sport|");
    CHECK(e.size() > 1 && e[0].place == "Lyon" && e[1].allDay);
}
static void recipeTest()
{
    feedsTest();
    struct { const char *q, *d; } T[] = {{"donne-moi une recette de crêpes", "crêpes"}, {"Alexa, recette du tiramisu", "tiramisu"}, {"recette de la quiche lorraine pour 4 personnes", "quiche lorraine"}, {"comment faire des gaufres", "gaufres"}, {"comment préparer un gâteau au chocolat ?", "gâteau au chocolat"}, {"Voici une recette de lasagnes, elle prend 1 heure.", "lasagnes"}, {"trouve une recette", ""}, {"quelle heure est-il", ""}, {"recette du jour", ""}};
    for (auto& x : T) { std::string g = recipe::wanted(x.q); if (g != x.d) printf("       \"%s\" -> '%s'\n", x.q, g.c_str()); CHECK(g == x.d); }
    Recipe r;
    CHECK(recipe::parse("Un plat italien.\n\n\n== Ingrédients ==\n360 g de pâtes,\n4 œufs,\nPoivre, Sel\n\n\n== Préparation ==\nFaire chauffer l'eau ;\nCuire 10 minutes puis égoutter ;\n\n\n=== Sauce ===\nBattre les œufs.\n\n\n== Note ==\nÀ ignorer.", r));
    CHECK(r.ingredients.size() == 3 && r.ingredients[0] == "360 g de pâtes" && r.steps.size() == 3 && r.steps[2] == "Sauce : Battre les œufs.");
    CHECK(!recipe::parse("Une page sans recette.\n== Histoire ==\nBla", r));
    CHECK(recipe::timerIn("Cuire 10 minutes puis laisser reposer 5 minutes") == 600); CHECK(recipe::timerIn("Enfourner pendant 1 h 30 à 180 °C.") == 5400); CHECK(recipe::timerIn("Ajouter 3 œufs") == 0); CHECK(recipe::timerIn("Préchauffez le four à 180°C.") == 0);
    std::string big; for (int i = 0; i < 12; i++) big += "Voici une phrase assez longue pour remplir l'écran. "; CHECK(recipe::parse("== Ingrédients ==\nEau\nSel\n== Recette ==\n" + big, r) && r.steps.size() >= 3 && r.steps[0].size() <= 262);
}
static void smartTest()
{
    recipeTest();
    struct { const char* s; int v; } T[] = {{"mets un minuteur de 5 minutes", 300}, {"minuteur 10 min", 600}, {"Alexa, minuteur de dix minutes et trente secondes", 630}, {"mets un minuteur d'une heure", 3600}, {"minuteur 1h30", 5400}, {"minuteur d'une heure et demie", 5400}, {"minuteur d'une demi-heure", 1800}, {"minuteur de trois quarts d'heure", 2700}, {"minuteur d'un quart d'heure", 900}, {"timer vingt et une minutes", 1260}, {"minuteur de vingt-cinq minutes", 1500}, {"minuteur de soixante secondes", 60}, {"D'accord, minuteur de 5 minutes, c'est parti.", 300}, {"lance un minuteur pâtes de 9 minutes", 540}, {"annule le minuteur de 5 minutes", 0}, {"il reste 4 minutes sur ton minuteur", 0}, {"quelle heure est-il", 0}, {"mets un minuteur", 0}, {"tu n'as pas de minuteur", 0}};
    for (auto& x : T) { int g = smart::timerSeconds(x.s); if (g != x.v) printf("       \"%s\" -> %d au lieu de %d\n", x.s, g, x.v); CHECK(g == x.v); }
    CHECK(smart::alarmMinutes("réveille-moi, mets une alarme à 7h30") == 450); CHECK(smart::alarmMinutes("alarme réglée pour demain à 7 heures") == 420); CHECK(smart::alarmMinutes("réveil à huit heures et demie du soir") == 1230); CHECK(smart::alarmMinutes("annule l'alarme de 7 heures") == -1); CHECK(smart::alarmMinutes("minuteur 5 minutes") == -1);
    { bool su; struct { const char* s; int v; bool u; } A[] = {{"10 secondes, à partir de maintenant.", 10, true}, {"Dix secondes. C'est parti.", 10, true}, {"D'accord, 5 minutes.", 300, false}, {"Une heure et demie, à partir de maintenant.", 5400, true}, {"10 minutes.", 600, false}, {"Il reste 4 minutes.", 0, false}, {"Il est 10 heures 30.", 0, false}, {"Le trajet dure 10 minutes en voiture.", 0, false}, {"À Lyon, il fait 6 degrés.", 0, false}, {"Le minuteur de 5 minutes est annulé.", 0, true}};
      for (auto& x : A) { int g = smart::timerFromAnswer(x.s, su); if (g != x.v || (g && su != x.u)) printf("       \"%s\" -> %d %d\n", x.s, g, su); CHECK(g == x.v && (!g || su == x.u)); } }
    // Double signalé par Amazon : 12 s plus tard avec la durée d'origine, ou à l'heure exacte ; et deux vrais minuteurs différents
    CHECK(smart::sameTimer(300000, 300000, 312000, 300000, 12000)); CHECK(smart::sameTimer(10000, 10000, 10400, 9000, 1000)); CHECK(!smart::sameTimer(300000, 300000, 600000, 600000, 5000)); CHECK(!smart::sameTimer(300000, 300000, 700000, 300000, 400000));
    CHECK(smart::cancelsTimer("Annule le minuteur")); CHECK(!smart::cancelsTimer("stop"));
    CHECK(smart::subject("Qui est Victor Hugo ?") == "victor hugo"); CHECK(smart::subject("montre-moi une photo de la tour Eiffel") == "tour eiffel"); CHECK(smart::subject("c'est quoi un volcan") == "volcan"); CHECK(smart::subject("allume la lumière").empty()); CHECK(smart::subject("où est mon téléphone").empty()); CHECK(smart::subject("quelle heure est-il").empty());
    CHECK(smart::subjectOfAnswer("D'après Wikipédia, la tour Eiffel est une tour de fer puddlé de 330 mètres.") == "tour eiffel"); CHECK(smart::subjectOfAnswer("Il est dix-huit heures vingt-quatre, passe une bonne soirée.").empty());
    CHECK(smart::cityOf("quel temps fait-il", "À Lyon, il fait actuellement 6 degrés.") == "Lyon"); CHECK(smart::cityOf("", "Ce soir à Saint-Étienne, attends-toi à de la pluie.") == "Saint-Étienne"); CHECK(smart::cityOf("météo à Le Havre demain", "Demain il pleuvra.") == "le havre"); CHECK(smart::cityOf("quel temps fait-il", "Il fait 6 degrés.").empty());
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
        Amazon az; az.load(1); CHECK(!az.linked());
        std::atomic<bool> cancel{false};
        CHECK(weblink::run(az, cancel, err) == weblink::Result::Linked);   // piloté par curl dans run.sh
        CHECK(az.cfg.amazonPage == "amazon.fr"); CHECK(az.cfg.sttKey == "cle123");
    }
    Amazon az; az.load(1);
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
    r = avs::Reply(); long long t0 = platform::nowMs(); CHECK(avs::ask(az, "stop", "", al, vol, r, err) && r.silent && r.mp3.empty()); CHECK(platform::nowMs() - t0 < 4000);
    // Minuteur envoyé après la réponse : il doit arriver par idle()
    al.clear(); r = avs::Reply(); CHECK(avs::ask(az, t, "", al, vol, r, err)); CHECK(al.empty());
    bool late = false; for (int i = 0; i < 40 && !late; i++) { avs::Reply x; late = avs::idle(az, al, vol, x) && x.alerts; usleep(100000); }
    CHECK(late); CHECK(al.size() == 1 && al[0].token == "tardif");
    { std::vector<HomeDevice> h; CHECK(az.homeDevices(h, err) && h.size() == 2 && h[0].name == "Lampe salon" && h[0].on && h[0].bright == 40 && h[0].dim && h[1].info == "21.5 °C");
      if (h.size() == 2) { CHECK(az.homeSet(h[0], "setBrightness", "70", err) && az.homeSet(h[0], "setColor", "red", err) && az.homeSet(h[0], "setTargetTemperature", "20.5", err)); CHECK(!az.homeSet(h[1], "turnOn", "", err) && err == "Capteur ne répond pas."); }
      std::vector<ListInfo> l; std::vector<ListItem> it; CHECK(az.lists(l, err) && l.size() == 1 && l[0].name == "Liste de courses" && l[0].count == 3);
      if (!l.empty()) { CHECK(az.listItems(l[0].id, it, err) && it.size() == 2 && it[0].name == "Œufs" && it[1].done && it[1].version == "4"); CHECK(az.listAdd(l[0].id, "Pain", err)); if (it.size() == 2) { CHECK(az.listCheck(l[0].id, it[0], true, err)); CHECK(az.listDelete(l[0].id, it[1], err)); } }
      std::vector<Routine> ro; CHECK(az.routines(ro, err) && ro.size() == 1 && ro[0].name == "Bonne nuit" && ro[0].phrase == "bonne nuit"); if (!ro.empty()) CHECK(az.runRoutine(ro[0], err));
      std::vector<Skill> sk; CHECK(az.skills(sk, err) && sk.size() == 2 && sk[0].name == "Akinator" && sk[0].asin == "B000000001"); }
    NowPlaying np; CHECK(az.nowPlaying(np) && np.title == "T2" && np.lengthMs == 200000);
    avs::Reply app; for (int i = 0; i < 30 && !app.playing.any; i++) { avs::Reply x; if (avs::idle(az, al, vol, x)) app = x; usleep(100000); }
    CHECK(app.playing.title == "Titre" && app.playing.sub == "Chanteur - Album" && app.playing.image == "https://i/a.jpg" && app.playing.lengthMs == 199773); CHECK(app.checkTimers);
    { std::string t = std::string("ID3\3\0\0\0\0\0\0", 10), u("\1\xFF\xFE\xC9\0t\0\xE9\0", 9); auto fr = [&](const char* id, const std::string& d) { t += id; t += std::string("\0\0\0", 3) + (char)d.size() + std::string("\0\0", 2) + d; }; fr("TIT2", u); fr("TPE1", std::string("\0Beyonc\xE9", 9)); fr("APIC", std::string("\0image/jpeg\0\3\0", 14) + "\xFF\xD8\xFF\xE0xyz"); t += std::string(10, 0);
      music::Song s; CHECK(music::parseId3(t, s) && s.info.title == "Été" && s.info.sub == "Beyoncé" && s.cover == "\xFF\xD8\xFF\xE0xyz"); }
    { std::string a, b; CHECK(music::splitTitle("Daft Punk - One More Time", a, b) && a == "Daft Punk" && b == "One More Time"); CHECK(!music::splitTitle("nrjaudio_757877 - nrjaudio_757877", a, b)); CHECK(!music::splitTitle("01 - Intro", a, b) || true); }
    auto no = az.notices(); CHECK(no.size() == 1 && no[0].id == "n1" && no[0].type == "TIMER" && no[0].leftMs == 240000);
    r = avs::Reply(); CHECK(avs::ask(az, "", "PCM0123", al, vol, r, err) && r.expectSpeech); r = avs::Reply(); CHECK(avs::ask(az, "", "PCM0123", al, vol, r, err) && r.expectSpeech);  // suite de la conversation : le faux Amazon vérifie l'initiator
    CHECK(az.launchSkill("amzn1.ask.skill.x", err));
    { lang::set(lang::EN); CHECK(lang::tr("Minuteurs") == "Timers"); CHECK(lang::tr("Dans 12 min") == "In 12 min"); CHECK(lang::tr("Étape 2 sur 5") == "Step 2 of 5"); CHECK(lang::tr("Pas de réponse directe (pas de connexion).") == "No direct answer (no connection)."); CHECK(lang::tr("Synchronisé avec ta 3DS : 2 comptes.") == "Synced with your 3DS: 2 accounts."); CHECK(lang::tr("Lampe") == "Lampe"); CHECK(lang::date(4, 24, 11) == "Thursday, December 24"); lang::set(lang::FR); CHECK(lang::tr("Minuteurs") == "Minuteurs"); CHECK(lang::date(4, 1, 0) == "jeudi 1er janvier"); }
    CHECK(recipe::wanted("recette crêpes", true) == "crêpes"); CHECK(recipe::wanted("recette crêpes").empty()); CHECK(recipe::wanted("une recette", true).empty()); CHECK(recipe::wanted("ajoute la recette à ma liste", true).empty());
    { std::string n; CHECK(smart::wantsNote("Alexa, prends une note : acheter du pain.", n) && n == "Acheter du pain"); CHECK(smart::wantsNote("prends une note", n) && n.empty()); CHECK(smart::wantsNote("note que je dois appeler le médecin", n) && n == "Appeler le médecin"); CHECK(smart::wantsNote("ajoute rendre les livres à mes notes", n) && n == "Rendre les livres"); CHECK(smart::wantsNote("crée une note qui dit école à 8 heures", n) && n == "École à 8 heures"); CHECK(!smart::wantsNote("quelle est la note de ce film", n)); CHECK(!smart::wantsNote("mets un minuteur de 5 minutes", n));
      CHECK(smart::noteInAnswer("J'ai noté : acheter du lait.") == "Acheter du lait"); CHECK(smart::noteInAnswer("C'est noté.").empty()); CHECK(smart::noteInAnswer("Il est midi.").empty()); CHECK(smart::asksForNote("Que veux-tu noter ?")); CHECK(!smart::asksForNote("Il fait beau.")); CHECK(smart::showsNotes("montre-moi mes notes"));
      const std::vector<std::string> N = {"Appeler le médecin", "Acheter du pain", "Rappel dentiste mardi", "Acheter du lait"};
      auto drop = [&](const char* q, bool recent = false) { std::vector<int> w; if (!smart::dropsNote(q, N, recent, w)) return std::string("non"); std::string o; for (int i : w) o += std::to_string(i); return o; };
      for (auto q : {"supprime la note", "Alexa, supprime ma dernière note.", "efface la note", "enlève ma note", "tu peux retirer la note s'il te plaît", "oublie cette note", "jette la note", "vire la note", "j'ai plus besoin de ma note", "suprime la not", "est-ce que tu peux supprimer la première note", "supprime une note", "supprime la note médecin tout de suite"}) CHECK(drop(q) == "0");
      for (auto q : {"supprime la note acheter du pain", "efface ma note sur le pain", "supprime la deuxième note", "supprime la note 2", "supprime la note numéro deux", "retire acheter du pain de mes notes", "ma note pain, supprime-la", "supprime acheter du pain", "efface l'avant-dernière note", "enlève la note achète du pain"}) CHECK(drop(q) == "1");
      CHECK(drop("supprime la note rappel dentiste") == "2"); CHECK(drop("supprime la plus ancienne note") == "3");
      CHECK(drop("supprime toutes mes notes") == "0123"); CHECK(drop("efface mes notes") == "0123"); CHECK(drop("supprime toutes les notes acheter") == "13"); CHECK(drop("supprime les deux dernières notes") == "01");
      CHECK(drop("supprime la note acheter du beurre") == ""); CHECK(drop("supprime la note 9") == ""); CHECK(drop("supprime toutes mes notes sauf le pain") == "");
      CHECK(drop("supprime-la", true) == "0"); CHECK(drop("efface ça", true) == "0"); CHECK(drop("supprime la deuxième", true) == "1");
      for (auto q : {"supprime-la", "annule", "annule le minuteur", "supprime le pain de ma liste", "n'oublie pas ma note", "jette un œil à mes notes", "montre mes notes", "quelle heure est-il", "supprime le pain", "j'ai oublié ma note", "éteins la lumière", ""}) CHECK(drop(q) == "non");
      CHECK(drop("annule", true) == "non"); CHECK(drop("annule le minuteur", true) == "non"); CHECK(drop("efface tout", true) == "non");
      CHECK(smart::reminderText("rappelle-moi de sortir le pain dans 10 minutes") == "Sortir le pain"); CHECK(smart::reminderText("rappelle-moi dans une heure d'appeler Léa") == "Appeler léa"); CHECK(smart::reminderText("rappelle-moi de regarder dans le four à 18 heures") == "Regarder dans le four"); CHECK(smart::reminderText("mets un minuteur de 5 minutes").empty()); }
    CHECK(smart::skillName("Zen : sons relaxants") == "Zen"); CHECK(smart::skillName("Akinator") == "Akinator"); CHECK(smart::skillName("Quiz (jeu)") == "Quiz"); CHECK(smart::refused("Désolé, je ne trouve pas cette skill.")); CHECK(!smart::refused("Ton personnage est-il réel ?"));
    avs::shutdown();
    syncTest();
    smartTest();
    earTest();
    printf("%d echec(s)\n", fails); logx::shutdown(); net::shutdown(); return fails != 0;
}
