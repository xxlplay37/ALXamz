// Client Alexa pour 3DS (non officiel, sans PC).
// Trois threads : interface (ici), réseau (worker) et micro (mic.cpp).
#include "amazon.h"
#include "audio.h"
#include "avs.h"
#include "card.h"
#include "gfx.h"
#include "images.h"
#include "log.h"
#include "mic.h"
#include "net.h"
#include "platform.h"
#include "player.h"
#include "prefs.h"
#include "ui.h"
#include "util.h"
#include "weblink.h"

#include <3ds.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <ctime>
#include <deque>
#include <dirent.h>
#include <malloc.h>
#include <string>
#include <vector>

namespace {
constexpr const char* HERE = "3ds";  // faux numéro de série : Alexa répond directement sur la console

struct Job {
    enum Kind { Connect, Link, Unlink, Text, Voice, DropAlert, Event, Quit } kind;
    std::string data;    // Text : phrase ; Voice : PCM 16 kHz ; DropAlert : jeton ; Event : JSON
    std::string serial;  // appareil visé ; Event : « Interface.Nom »
};

LightLock s_lock;   // protège s_jobs, s_out et s_state
LightEvent s_wake;  // nouvelle tâche
std::deque<Job> s_jobs;
std::deque<Bubble> s_out;
struct Shared {
    std::string status = "Démarrage...", link;
    bool busy = true, linking = false, linked = false, voiceKey = false;
    bool expect = false;  // Alexa attend une suite
    std::vector<Device> devices;
    std::vector<avs::Alert> alerts;
    std::string preferred;
    int version = 0;  // change quand la liste d'appareils change
    int volume = 80;
    // Musique et résultats reçus d'Alexa, à traiter par le thread principal
    std::vector<avs::Play> plays;
    bool stopMusic = false, clearQueue = false;
    NowPlaying now;
    Card card;
    int nowVersion = 0, cardVersion = 0;
    Picture pics[8];          // mêmes numéros que View::pic
    bool picReady[8] = {false};
    // État du lecteur, joint aux messages envoyés à Alexa
    std::string pToken, pState = "IDLE";
    long long pOffset = 0;
} s_state;
std::atomic<bool> s_cancel{false};

struct Guard {
    Guard() { LightLock_Lock(&s_lock); }
    ~Guard() { LightLock_Unlock(&s_lock); }
};

void push(Job j)
{
    Guard g;
    if (j.kind != Job::Event && j.kind != Job::DropAlert) s_state.busy = true;
    s_jobs.push_back(std::move(j));
    LightEvent_Signal(&s_wake);
}
void say(Bubble::Who w, const std::string& t)
{
    Guard g;
    s_out.push_back({w, t});
}
void status(const std::string& t)
{
    Guard g;
    s_state.status = t;
}

// ---------------------------------------------------------------- Thread réseau
std::vector<avs::Alert> s_alerts;  // utilisé par le thread réseau seulement ; copie dans s_state

void publish(Amazon& az)
{
    Guard g;
    s_state.linked = az.linked();
    s_state.voiceKey = !az.cfg.sttKey.empty();
    s_state.devices = az.devices;
    s_state.preferred = az.cfg.lastDevice;
    s_state.alerts = s_alerts;
    s_state.version++;
}

void doConnect(Amazon& az)
{
    if (!az.linked()) {
        say(Bubble::Info, "Bienvenue ! Relie ton compte Amazon dans Réglages.");
        return;
    }
    status("Connexion à Alexa...");
    std::string err;
    if (!az.connect(err)) {
        say(Bubble::Info, err);
        return;
    }
    LOG("connecte, %u appareils", (unsigned)az.devices.size());
}

void doLink(Amazon& az)
{
    std::string ip = platform::localIp(), err;
    if (ip.empty()) {
        say(Bubble::Info, "Pas de Wi-Fi. Active-le, puis relance l'application.");
        return;
    }
    {
        Guard g;
        s_state.linking = true;
        s_state.link = "http://" + ip + ":" + std::to_string(weblink::PORT);
        s_state.status = "En attente du téléphone...";
    }
    weblink::Result r = weblink::run(az, s_cancel, err);
    {
        Guard g;
        s_state.linking = false;
    }
    if (r == weblink::Result::Linked) {
        avs::shutdown();
        doConnect(az);
        if (!az.devices.empty()) say(Bubble::Info, "Compte relié. Dis « Alexa » !");
    } else if (r == weblink::Result::Error)
        say(Bubble::Info, err);
}

void remember(Amazon& az, const std::string& serial)
{
    if (az.cfg.lastDevice == serial) return;
    az.cfg.lastDevice = serial;
    az.save();
}

// Images : téléchargées après la réponse, sans bloquer une nouvelle demande.
void loadPicture(int slot, const std::string& url, int w, int h, int radius)
{
    Picture p;
    if (url.empty() || !images::load(url, w, h, radius, p)) return;
    Guard g;
    s_state.pics[slot] = std::move(p);
    s_state.picReady[slot] = true;
}

// Musique et cartes contenues dans une réponse.
void deliver(const avs::Reply& r)
{
    {
        Guard g;
        if (r.stopMusic) s_state.stopMusic = true;
        if (r.clearQueue) s_state.clearQueue = true;
        s_state.plays.insert(s_state.plays.end(), r.plays.begin(), r.plays.end());
        if (r.playing.any) {
            s_state.now = r.playing;
            s_state.nowVersion++;
        }
        if (r.card.kind != Card::None) {
            s_state.card = r.card;
            s_state.cardVersion++;
        }
    }
}
void loadPictures(const avs::Reply& r)
{
    {
        Guard g;
        if (s_jobs.empty()) s_state.busy = false;
    }
    if (r.card.kind != Card::None) {
        bool weather = r.card.kind == Card::Weather;
        loadPicture(0, r.card.image, weather ? 80 : 150, weather ? 64 : 180, weather ? 0 : 14);
        for (size_t i = 0; i < r.card.days.size() && i < 5; i++) loadPicture(1 + i, r.card.days[i].image, 40, 36, 0);
    }
    if (r.playing.any) {
        loadPicture(6, r.playing.image, 150, 150, 16);
        loadPicture(7, r.playing.image, 44, 44, 10);
    }
}

// Demande directe : la voix d'Alexa sort de la 3DS. false si Amazon n'a pas donné de réponse.
bool askHere(Amazon& az, const std::string& text, const std::string& pcm)
{
    status("Alexa réfléchit...");
    avs::Reply r;
    std::string err;
    int volume;
    {
        Guard g;
        volume = s_state.volume;
    }
    const int before = volume;
    const size_t alerts = s_alerts.size();
    bool ok = avs::ask(az, text, pcm, s_alerts, volume, r, err);
    if (volume != before) {
        Guard g;
        s_state.volume = volume;
    }
    if (!ok) {
        say(Bubble::Info, "Pas de réponse directe (" + err + ").");
        return false;
    }
    remember(az, HERE);
    deliver(r);
    audio::setVolume(volume / 100.0f);
    bool sound = !r.mp3.empty() && audio::play(r.mp3);
    if (r.expectSpeech) {
        Guard g;
        s_state.expect = true;
    } else if (r.text.empty() && !r.mp3.empty()) {  // pas de sous-titre : on le cherche dans l'historique
        status("Alexa répond...");
        Device self;
        self.serial = az.cfg.deviceSerial;
        r.text = az.readAnswer(self, text);
    }
    if (!r.text.empty()) say(Bubble::Alexa, r.text);
    else if (sound) say(Bubble::Alexa, "(réponse vocale)");
    else if (!r.mp3.empty()) say(Bubble::Info, "Réponse reçue, mais le son ne marche pas.");
    else if (s_alerts.size() > alerts) say(Bubble::Alexa, "C'est noté.");
    else if (r.plays.empty() && r.card.kind == Card::None) say(Bubble::Alexa, "C'est fait.");
    loadPictures(r);
    return true;
}

void doText(Amazon& az, const std::string& raw, const std::string& serial)
{
    std::string text = normalizeCommand(raw), err;
    if (text.empty()) return;
    if (serial == HERE) {
        if (askHere(az, text, "")) return;
        for (auto& d : az.devices)
            if (d.speaker && d.online) return doText(az, text, std::string(d.serial));
        return;
    }
    const Device* dev = nullptr;
    for (auto& d : az.devices)
        if (d.serial == serial) dev = &d;
    if (!dev) {
        say(Bubble::Info, "Appareil introuvable. Touche « Actualiser » dans Appareils.");
        return;
    }
    Device d = *dev;
    status("Envoi à " + d.name + "...");
    if (!az.sendCommand(d, text, err)) {
        say(Bubble::Info, err);
        return;
    }
    remember(az, d.serial);
    status("J'attends la réponse...");
    std::string a = az.readAnswer(d, text);
    say(a.empty() ? Bubble::Info : Bubble::Alexa, a.empty() ? "Envoyé à " + d.name + "." : a);
}

void doVoice(Amazon& az, const Job& j)
{
    if (j.serial == HERE) {
        say(Bubble::Me, "(message vocal)");
        if (askHere(az, "", j.data)) return;
    }
    if (az.cfg.sttKey.empty()) return;
    std::string text, err;
    status("Reconnaissance vocale...");
    if (!az.transcribe(pcmToWav(j.data, 16000), text, err)) {
        say(Bubble::Info, err);
        return;
    }
    say(Bubble::Me, text);
    std::string target = j.serial;
    for (auto& d : az.devices)
        if (target == HERE && d.speaker && d.online) target = d.serial;
    if (target != HERE) doText(az, text, target);
}

void doEvent(Amazon& az, const Job& j)
{
    avs::Reply r;
    std::string err;
    int volume;
    {
        Guard g;
        volume = s_state.volume;
    }
    size_t dot = j.serial.rfind('.');
    avs::event(az, j.serial.substr(0, dot), j.serial.substr(dot + 1), j.data, s_alerts, volume, r, err);
    deliver(r);
    loadPictures(r);
}

void worker(void*)
{
    Amazon az;
    az.load();
    publish(az);
    for (;;) {
        Job j;
        bool have = false;
        {
            Guard g;
            if (!s_jobs.empty()) {
                j = std::move(s_jobs.front());
                s_jobs.pop_front();
                have = true;
            }
            s_state.busy = have && j.kind != Job::Event && j.kind != Job::DropAlert;
            avs::setPlayer(s_state.pToken, s_state.pOffset, s_state.pState);
            if (!have) s_state.status = az.linked() ? "Prêt" : "Compte non relié";
        }
        if (!have) {
            LightEvent_Wait(&s_wake);
            continue;
        }
        switch (j.kind) {
        case Job::Connect: doConnect(az); break;
        case Job::Link: doLink(az); break;
        case Job::Unlink:
            az.unlink();
            avs::shutdown();
            s_alerts.clear();
            say(Bubble::Info, "Compte déconnecté de cette 3DS.");
            break;
        case Job::Text: doText(az, j.data, j.serial); break;
        case Job::Voice: doVoice(az, j); break;
        case Job::DropAlert:
            for (size_t i = s_alerts.size(); i-- > 0;)
                if (s_alerts[i].token == j.data) s_alerts.erase(s_alerts.begin() + i);
            break;
        case Job::Event: doEvent(az, j); break;
        case Job::Quit: return;
        }
        publish(az);
    }
}

// ---------------------------------------------------------------- Raccourcis
#define QUICK_FILE DATA_DIR "/raccourcis.txt"  // une commande par ligne

void saveQuick(const std::vector<std::string>& q)
{
    if (FILE* f = fopen(QUICK_FILE, "w")) {
        for (auto& s : q) fprintf(f, "%s\n", s.c_str());
        fclose(f);
    }
}
std::vector<std::string> loadQuick()
{
    std::vector<std::string> q;
    if (FILE* f = fopen(QUICK_FILE, "r")) {
        char line[256];
        while (q.size() < 12 && fgets(line, sizeof(line), f)) {
            std::string s = trim(line);
            if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
            if (!s.empty()) q.push_back(s);
        }
        fclose(f);
    }
    if (q.empty()) {
        q = {"Quelle heure est-il", "Quel temps fait-il", "Raconte une blague", "Stop", "Allume la lumière", "Éteins la lumière", "Mets un minuteur de 5 minutes", "Quelles sont les infos"};
        saveQuick(q);
    }
    return q;
}

// ---------------------------------------------------------------- Radios et musique de la carte SD
struct Station { std::string name, url; };
std::vector<Station> loadRadios()
{
    const char* path = DATA_DIR "/radios.txt";  // « Nom|adresse » par ligne, modifiable
    FILE* f = fopen(path, "r");
    if (!f) {
        if (FILE* in = fopen("romfs:/radios.txt", "r")) {
            if (FILE* out = fopen(path, "w")) {
                char b[1024];
                size_t n;
                while ((n = fread(b, 1, sizeof(b), in)) > 0) fwrite(b, 1, n, out);
                fclose(out);
            }
            fclose(in);
        }
        f = fopen(path, "r");
        if (!f) f = fopen("romfs:/radios.txt", "r");
    }
    std::vector<Station> r;
    char line[512];
    while (f && r.size() < 60 && fgets(line, sizeof(line), f)) {
        std::string s = trim(line);
        size_t p = s.find('|');
        if (p != std::string::npos && p > 0 && s.compare(p + 1, 4, "http") == 0) r.push_back({trim(s.substr(0, p)), trim(s.substr(p + 1))});
    }
    if (f) fclose(f);
    return r;
}
std::vector<Station> loadFiles()
{
    std::vector<Station> r;
    if (DIR* d = opendir("sdmc:/music")) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.size() < 5 || n[0] == '.' || r.size() >= 300) continue;
            std::string x = n.substr(n.size() - 4);
            for (char& c : x) c |= 32;
            if (x == ".mp3" || x == ".aac") r.push_back({n.substr(0, n.size() - 4), "sdmc:/music/" + n});
        }
        closedir(d);
    }
    std::sort(r.begin(), r.end(), [](const Station& a, const Station& b) { return a.name < b.name; });
    return r;
}

// ---------------------------------------------------------------- Minuteurs créés sur la console (gardés si on quitte)
struct LocalTimer { std::string token; long long due = 0, total = 0; };
#define TIMER_FILE DATA_DIR "/minuteurs.txt"
void saveTimers(const std::vector<LocalTimer>& t)
{
    if (FILE* f = fopen(TIMER_FILE, "w")) {
        for (auto& x : t) fprintf(f, "%lld %lld\n", x.due, x.total);
        fclose(f);
    }
}
std::string timerToken()
{
    static int n = 0;
    return "local:" + std::to_string(++n);
}
std::vector<LocalTimer> loadTimers()
{
    std::vector<LocalTimer> t;
    long long due, total;
    if (FILE* f = fopen(TIMER_FILE, "r")) {
        while (t.size() < 10 && fscanf(f, "%lld %lld", &due, &total) == 2)
            if (due > platform::nowMs() - 60000) t.push_back({timerToken(), due, total});
        fclose(f);
    }
    return t;
}

std::string askText(const char* hint, const char* ok, const std::string& initial)
{
    static SwkbdState kb;
    char buf[401] = "";
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, 200);
    swkbdSetHintText(&kb, hint);
    if (!initial.empty()) swkbdSetInitialText(&kb, initial.c_str());
    swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    swkbdSetButton(&kb, SWKBD_BUTTON_LEFT, "Annuler", false);
    swkbdSetButton(&kb, SWKBD_BUTTON_RIGHT, ok, true);
    return swkbdInputText(&kb, buf, sizeof(buf)) == SWKBD_BUTTON_RIGHT ? buf : "";
}

// ---------------------------------------------------------------- Écrans éteints au repos
bool s_dark = false;
void backlight(bool on)
{
    if (s_dark == !on) return;
    if (R_FAILED(gspLcdInit())) return;
    if (on) GSPLCD_PowerOnBacklight(GSPLCD_SCREEN_BOTH);
    else GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTH);
    gspLcdExit();
    s_dark = !on;
}
// Menu HOME ou mise en veille : on ne laisse jamais la console avec les écrans éteints.
void onApt(APT_HookType t, void*)
{
    if (t == APTHOOK_ONSUSPEND || t == APTHOOK_ONSLEEP || t == APTHOOK_ONEXIT) backlight(true);
}

const char* alertName(const std::string& type) { return type == "TIMER" ? "Minuteur" : type == "ALARM" ? "Alarme" : "Rappel"; }

void readClock(View& v)
{
    static const char* D[] = {"dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi"};
    static const char* M[] = {"janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août", "septembre", "octobre", "novembre", "décembre"};
    time_t t = time(nullptr);  // la 3DS donne déjà l'heure locale
    struct tm* m = gmtime(&t);
    char b[64];
    snprintf(b, sizeof(b), "%02d:%02d", m->tm_hour, m->tm_min);
    v.clock = b;
    snprintf(b, sizeof(b), "%s %d%s %s", D[m->tm_wday], m->tm_mday, m->tm_mday == 1 ? "er" : "", M[m->tm_mon]);
    v.date = b;
}
} // namespace

int main()
{
    osSetSpeedupEnable(true);  // sans effet sur une ancienne 3DS
    gfxInitDefault();
    romfsInit();
    logx::init();
    LOG("Alexa 3DS, build %s", BUILD_STAMP);
    gfx::init();

    static u32* socBuf = (u32*)memalign(0x1000, 0x100000);
    Result soc = socBuf ? socInit(socBuf, 0x100000) : -1;
    Result ssl = sslcInit(0);
    bool netOk = net::init();
    bool micOk = mic::init();
    audio::init();
    player::init();
    LOG("soc 0x%08lX, sslc 0x%08lX, curl %d, micro %d", (unsigned long)soc, (unsigned long)ssl, netOk, micOk);

    Prefs prefs;
    prefs.load();
    LightLock_Init(&s_lock);
    LightEvent_Init(&s_wake, RESET_ONESHOT);
    s_state.volume = prefs.volume;
    audio::setVolume(prefs.volume / 100.0f);
    push({Job::Connect, "", ""});
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // Priorité plus basse que l'affichage, pour que l'interface reste fluide.
    Thread th = R_SUCCEEDED(soc) && R_SUCCEEDED(ssl) && netOk ? threadCreate(worker, nullptr, 128 * 1024, prio + 1, -2, false) : nullptr;
    if (!th) {
        ui::add(Bubble::Info, "Impossible de démarrer le réseau. Vérifie le Wi-Fi, puis relance l'application.");
        s_state.busy = false;
        s_state.status = "Hors ligne";
    }
    aptHookCookie hook;
    aptHook(&hook, onApt, nullptr);

    std::vector<std::string> quick = loadQuick();
    std::vector<Device> devices;
    int sel = 0, seen = 0, idle = 0, confirm = 0;
    u64 pressedAt = 0;
    bool holding = false, prefsDirty = false, expect = false;
    std::string preferred, ringing;  // jeton de l'alarme en cours
    u64 ringUntil = 0;
    std::vector<std::string> rung;   // alarmes déjà arrêtées, en attente du thread réseau

    const std::vector<Station> radios = loadRadios(), files = loadFiles();
    std::vector<LocalTimer> timers = loadTimers();
    std::vector<avs::Play> plays;    // attendent la fin de la voix
    int radioOn = -1, fileOn = -1, nowSeen = 0, cardSeen = 0, pic[8] = {0};
    Card card;
    NowPlaying now_;
    long long cardUntil = 0, chronoBase = 0, chronoFrom = 0;
    bool chronoOn = false;
    float musicVol = prefs.volume / 100.0f;
    auto dropPics = [&](int a, int b) {
        for (int i = a; i <= b; i++) {
            gfx::freeImage(pic[i]);
            pic[i] = 0;
        }
    };
    auto closeCard = [&]() {
        card = Card();
        dropPics(0, 5);
    };
    auto tell = [&](const char* event, const std::string& json) {  // prévient Alexa de l'état du lecteur
        if (th) push({Job::Event, json, event});
    };
    auto startFile = [&](int i) {
        player::Track t;
        t.url = files[i].url;
        t.title = files[i].name;
        t.sub = "Carte SD";
        t.origin = player::File;
        player::play(t);
        fileOn = i;
        radioOn = -1;
    };

    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        if (down & KEY_START) break;
        if (s_dark && down) {  // le premier appui ne fait que rallumer l'écran
            backlight(true);
            down = held = 0;
            idle = 0;
        }
        idle = down || held ? 0 : idle + 1;

        View v;
        std::deque<Bubble> out;
        std::vector<avs::Alert> alerts;
        bool voiceKey;
        {
            Guard g;
            v.status = s_state.status;
            v.link = s_state.link;
            v.busy = s_state.busy;
            v.linking = s_state.linking;
            v.linked = s_state.linked;
            voiceKey = s_state.voiceKey;
            alerts = s_state.alerts;
            out.swap(s_out);
            const player::Info pi = player::info();
            // Les radios locales sont annoncées aussi : « Alexa, stop » les arrête.
            s_state.pToken = pi.track.origin == player::Alexa ? pi.track.token : pi.state == player::Idle ? "" : "musique-locale";
            s_state.pOffset = pi.posMs;
            s_state.pState = pi.state == player::Idle ? "IDLE" : pi.state == player::Paused ? "PAUSED" : "PLAYING";
            v.music = pi.state;
            v.posMs = pi.posMs;
            v.song = !pi.live.empty() ? pi.live : pi.track.title;
            v.artist = !pi.live.empty() ? pi.track.title : pi.track.sub;
            v.canSkip = pi.track.origin != player::Radio;
            if (s_state.stopMusic) {
                player::stop();
                plays.clear();
            }
            if (s_state.clearQueue) player::clearQueue();
            s_state.stopMusic = s_state.clearQueue = false;
            plays.insert(plays.end(), s_state.plays.begin(), s_state.plays.end());
            s_state.plays.clear();
            if (nowSeen != s_state.nowVersion) {
                nowSeen = s_state.nowVersion;
                now_ = s_state.now;
                dropPics(6, 7);
            }
            if (cardSeen != s_state.cardVersion) {
                cardSeen = s_state.cardVersion;
                closeCard();
                card = s_state.card;
                cardUntil = platform::nowMs() + 45000;
                ui::cardShown();
            }
            for (int i = 0; i < 8; i++)
                if (s_state.picReady[i]) {
                    s_state.picReady[i] = false;
                    gfx::freeImage(pic[i]);
                    pic[i] = i >= 6 || card.kind != Card::None ? gfx::makeImage(s_state.pics[i]) : 0;
                    s_state.pics[i] = Picture();
                }
            if (pi.track.origin == player::Alexa && pi.state != player::Idle) {
                if (now_.any) {
                    v.song = now_.title;
                    v.artist = now_.sub.empty() ? now_.provider : now_.sub;
                    v.lenMs = now_.lengthMs;
                }
                v.pic[6] = pic[6];
                v.pic[7] = pic[7];
            }
            if (s_state.expect) expect = true;
            s_state.expect = false;
            if (prefs.volume != s_state.volume) {  // Alexa a changé le volume
                prefs.volume = s_state.volume;
                prefsDirty = true;
            }
            if (seen != s_state.version) {
                std::string keep = sel < (int)devices.size() ? devices[sel].serial : s_state.preferred;
                devices.clear();
                if (s_state.linked) {
                    Device here;
                    here.name = "Cette 3DS";
                    here.serial = HERE;
                    here.online = here.speaker = true;
                    devices.push_back(here);
                    devices.insert(devices.end(), s_state.devices.begin(), s_state.devices.end());
                }
                seen = s_state.version;
                sel = 0;
                for (size_t i = 0; i < devices.size(); i++)
                    if (devices[i].serial == keep) sel = i;
            }
        }
        for (auto& b : out) ui::add(b.who, b.text);
        if (!out.empty()) idle = 0;
        const std::string serial = sel < (int)devices.size() ? devices[sel].serial : "";
        const bool canTalk = v.linked && (serial == HERE || voiceKey);

        // --- Minuteurs et alarmes
        const long long now = platform::nowMs();
        bool found = false;
        for (auto& t : timers) alerts.push_back({t.token, "TIMER", "", t.due, t.total});
        std::sort(alerts.begin(), alerts.end(), [](const avs::Alert& a, const avs::Alert& b) { return a.dueMs < b.dueMs; });
        std::vector<std::string> shown;  // jetons, dans l'ordre de v.alerts
        for (auto& a : alerts) {
            bool done = false;
            for (auto& r : rung) done = done || r == a.token;
            if (done) continue;
            v.alerts.push_back({alertName(a.type), a.dueMs - now, a.totalMs});
            shown.push_back(a.token);
            if (a.token == ringing) found = true;
            if (a.dueMs <= now && ringing.empty()) {
                ringing = a.token;
                ringUntil = now + 60000;
                found = true;
                LOG("alarme : sonne");
            }
        }
        for (size_t i = rung.size(); i-- > 0;) {
            bool still = false;
            for (auto& a : alerts) still = still || a.token == rung[i];
            if (!still) rung.erase(rung.begin() + i);
        }
        if (!ringing.empty() && !found) ringing.clear();  // annulée par la voix
        auto dropAlert = [&](const std::string& token) {
            if (token.compare(0, 6, "local:") == 0) {
                for (size_t i = timers.size(); i-- > 0;)
                    if (timers[i].token == token) timers.erase(timers.begin() + i);
                saveTimers(timers);
                return;
            }
            rung.push_back(token);
            if (th) push({Job::DropAlert, token, ""});
        };
        auto stopRing = [&]() {
            if (ringing.empty()) return;
            dropAlert(std::string(ringing));
            ringing.clear();
            audio::stop();
        };

        // --- Musique : démarre quand Alexa a fini de parler
        if (!plays.empty() && !audio::playing()) {
            for (auto& p : plays) {
                player::Track t;
                t.url = p.url;
                t.token = p.token;
                t.offsetMs = p.offsetMs;
                t.title = "Musique";
                t.sub = "Alexa";
                t.origin = player::Alexa;
                if (p.replaceQueue) player::clearQueue();
                if (p.enqueue) player::enqueue(t);
                else player::play(t);
            }
            plays.clear();
            radioOn = fileOn = -1;
        }
        player::Event pe;
        while (player::poll(pe)) {
            if (pe.origin == player::Alexa) {
                static const char* NAMES[] = {"", "PlaybackStarted", "PlaybackNearlyFinished", "PlaybackFinished", "PlaybackFailed", "PlaybackStopped"};
                std::string tok = "\"token\":\"" + jsonEscape(pe.token) + "\"", off = "\"offsetInMilliseconds\":" + std::to_string(pe.offsetMs);
                std::string json = "{" + tok + "," + off + "}";
                if (pe.kind == player::Event::Failed)
                    json = "{" + tok + ",\"currentPlaybackState\":{" + tok + "," + off + ",\"playerActivity\":\"STOPPED\"},\"error\":{\"type\":\"MEDIA_ERROR_UNKNOWN\",\"message\":\"" + jsonEscape(pe.message) + "\"}}";
                tell((std::string("AudioPlayer.") + NAMES[pe.kind]).c_str(), json);
            }
            if (pe.kind == player::Event::Failed) ui::add(Bubble::Info, "Lecture impossible : " + pe.message + ".");
            if (pe.kind == player::Event::Finished && pe.origin == player::File && fileOn >= 0 && fileOn + 1 < (int)files.size()) startFile(fileOn + 1);
        }
        {  // la musique baisse quand on se parle
            bool talk = mic::recording() || audio::playing() || (v.busy && !v.linking) || !ringing.empty();
            float want = prefs.volume / 100.0f * (talk ? 0.15f : 1);
            musicVol += (want - musicVol) * 0.2f;
            if (musicVol > want - 0.005f && musicVol < want + 0.005f) musicVol = want;
            audio::setMusicVolume(musicVol);
        }
        if (card.kind != Card::None && now > cardUntil && !audio::speaking()) closeCard();
        if (audio::speaking()) cardUntil = std::max(cardUntil, now + 20000);
        if (!ringing.empty()) {
            backlight(true);
            idle = 0;
            if ((u64)now > ringUntil) stopRing();
            else if (!mic::recording()) audio::sound(audio::Alarm);
        }

        for (auto& r : radios) v.radios.push_back(r.name);
        for (auto& f : files) v.files.push_back(f.name);
        v.playing = radioOn;
        v.playingFile = fileOn;
        v.card = card.kind != Card::None ? &card : nullptr;
        for (int i = 0; i < 6; i++) v.pic[i] = pic[i];
        v.chronoOn = chronoOn;
        v.chronoMs = chronoBase + (chronoOn ? now - chronoFrom : 0);
        v.prefs = prefs;
        v.speaking = audio::speaking();
        v.ringing = !ringing.empty();
        v.recording = mic::recording();
        v.level = mic::level();
        v.confirmUnlink = confirm > 0;
        if (confirm > 0) confirm--;
        v.quick = quick;
        v.sel = sel;
        v.build = std::string(BUILD_STAMP).substr(0, 10);
        for (auto& d : devices)
            v.devices.push_back({d.name, d.serial == HERE ? "Répond ici, avec la voix d'Alexa" : !d.online ? "Hors ligne" : d.speaker ? "En ligne" : "En ligne, sans garantie de réponse", d.online});
        readClock(v);
        if (v.recording) v.status = "Je t'écoute...";

        // --- Micro
        auto talk = [&](bool afterWake) {
            if (!v.linked) ui::add(Bubble::Info, "Relie d'abord ton compte dans Réglages.");
            else if (!canTalk) ui::add(Bubble::Info, "Pour parler à cet appareil, il faut une clé vocale (Réglages, Compte). Avec « Cette 3DS », pas besoin.");
            else if (v.busy || v.recording) return false;
            else {
                stopRing();
                audio::stop();
                closeCard();
                ui::setPage(ui::Home);
                if (mic::begin(afterWake)) return true;
                ui::add(Bubble::Info, "Micro indisponible.");
            }
            return false;
        };
        mic::configure(prefs.wake && canTalk && micOk, prefs.threshold());
        mic::mute(v.busy || v.linking || audio::playing());
        switch (mic::poll()) {
        case Ear::Woke:
            LOG("mot magique");
            backlight(true);
            idle = 0;
            talk(true);
            break;
        case Ear::Done:
            holding = false;
            if (prefs.sounds) audio::sound(audio::Sent);
            push({Job::Voice, mic::take(), serial});
            break;
        case Ear::Silent:
            holding = false;
            if (prefs.sounds) audio::sound(audio::Error);
            break;
        case Ear::None: break;
        }
        if (expect && !v.busy && !audio::playing()) {  // Alexa a posé une question
            expect = false;
            if (prefs.follow) talk(false);
        }

        // --- Boutons et écran tactile
        touchPosition t = {};
        if (held & KEY_TOUCH) hidTouchRead(&t);
        ui::Action a = ui::touch(v, down & KEY_TOUCH, held & KEY_TOUCH, t.px, t.py);
        using A = ui::Action;
        if (v.linking) {
            if ((down & KEY_B) || a.kind == A::CloseLink) s_cancel = true;
        } else {
            if (down & (KEY_L | KEY_R)) a.kind = A::MicDown;
            if (down & KEY_A) a.kind = A::Write;
            if (down & KEY_B) a.kind = A::StopSound;
            if (down & KEY_Y) a.kind = A::Refresh;
            if (down & KEY_SELECT) a.kind = A::Link;
            if (down & KEY_X) a.kind = A::PlayPause;
            if (down & KEY_DRIGHT) ui::nextTab(1);
            if (down & KEY_DLEFT) ui::nextTab(-1);
        }
        std::string cmd;
        bool changed = true;
        switch (a.kind) {
        case A::MicDown:
            if (mic::recording()) mic::finish();  // deuxième appui : envoyer tout de suite
            else if (th && talk(false)) {
                holding = true;
                pressedAt = osGetTime();
            }
            break;
        case A::StopSound:
            // Du plus urgent au moins urgent : sonnerie, voix, carte, musique.
            if (a.arg == 1) player::stop();
            else if (!ringing.empty()) stopRing();
            else if (mic::recording()) mic::cancel();
            else if (audio::playing()) audio::stop();
            else if (card.kind != Card::None) closeCard();
            else if (v.music) player::stop();
            if (a.arg == 1 || !v.music) plays.clear();
            expect = false;
            break;
        case A::PlayPause:
            if (v.music == player::Idle) {
                if (radios.empty()) break;
                a.kind = A::PlayRadio;
                a.arg = radioOn >= 0 ? radioOn : 0;
            } else {
                bool on = v.music != player::Paused;
                player::pause(on);
                player::Info pi = player::info();
                if (pi.track.origin == player::Alexa)
                    tell(on ? "AudioPlayer.PlaybackPaused" : "AudioPlayer.PlaybackResumed", "{\"token\":\"" + jsonEscape(pi.track.token) + "\",\"offsetInMilliseconds\":" + std::to_string(pi.posMs) + "}");
                break;
            }
            // fall through
        case A::PlayRadio: {
            player::Track t;
            t.url = radios[a.arg].url;
            t.title = radios[a.arg].name;
            t.sub = "Radio";
            player::play(t);
            radioOn = a.arg;
            fileOn = -1;
            break;
        }
        case A::PlayFile: startFile(a.arg); break;
        case A::Next:
        case A::Previous:
            if (fileOn >= 0) startFile((fileOn + (a.kind == A::Next ? 1 : files.size() - 1)) % files.size());
            else tell(a.kind == A::Next ? "PlaybackController.NextCommandIssued" : "PlaybackController.PreviousCommandIssued", "{}");
            break;
        case A::TimerStart:
            if (timers.size() < 10) {
                timers.push_back({timerToken(), now + a.arg * 1000LL, a.arg * 1000LL});
                saveTimers(timers);
                if (prefs.sounds) audio::sound(audio::Sent);
            }
            break;
        case A::TimerCancel:
            if (a.arg < (int)shown.size()) {
                if (shown[a.arg] == ringing) stopRing();
                else dropAlert(shown[a.arg]);
            }
            break;
        case A::ChronoToggle:
            if (chronoOn) chronoBase += now - chronoFrom;
            else chronoFrom = now;
            chronoOn = !chronoOn;
            break;
        case A::ChronoReset:
            chronoBase = 0;
            chronoFrom = now;
            break;
        case A::Write:
        case A::Quick:
            if (!v.linked) ui::add(Bubble::Info, "Relie d'abord ton compte dans Réglages.");
            else if (th && !v.busy && !v.recording) cmd = a.kind == A::Quick ? quick[a.arg] : askText("Que veux-tu dire à Alexa ?", "Envoyer", "");
            break;
        case A::EditQuick: {
            std::string s = trim(askText("Nouvelle commande pour ce raccourci", "Enregistrer", quick[a.arg]));
            if (!s.empty()) {
                quick[a.arg] = s;
                saveQuick(quick);
            }
            break;
        }
        case A::Select: sel = a.arg; break;
        case A::Refresh:
            if (th && !v.busy) push({Job::Connect, "", ""});
            break;
        case A::Link:
            if (th && !v.busy && !v.recording) {
                s_cancel = false;
                push({Job::Link, "", ""});
            }
            break;
        case A::Unlink:
            if (confirm > 0 && th && !v.busy) {
                confirm = 0;
                push({Job::Unlink, "", ""});
            } else
                confirm = 240;
            break;
        case A::ToggleWake: prefs.wake ^= 1; break;
        case A::Sens: prefs.sens = (prefs.sens + 1) % 3; break;
        case A::Follow: prefs.follow ^= 1; break;
        case A::Sounds: prefs.sounds ^= 1; break;
        case A::Theme: prefs.light ^= 1; break;
        case A::Accent: prefs.accent = (prefs.accent + 1) % 5; break;
        case A::Dim: prefs.dim ^= 1; break;
        case A::Volume: {
            prefs.volume = a.arg;
            Guard g;
            s_state.volume = a.arg;
            break;
        }
        default: changed = false;
        }
        if (a.kind == A::Volume) {
            audio::setVolume(prefs.volume / 100.0f);
            audio::sound(audio::Sent);
        }
        prefsDirty = prefsDirty || (changed && a.kind >= A::Sens) || a.kind == A::ToggleWake;
        if (prefsDirty) {
            prefs.save();
            prefsDirty = false;
        }
        if (!cmd.empty()) {
            stopRing();
            audio::stop();
            if (normalizeCommand(cmd) == "stop") player::stop();
            closeCard();
            ui::setPage(ui::Home);
            ui::add(Bubble::Me, cmd);
            push({Job::Text, cmd, serial});
        }
        // Appui court : arrêt automatique au silence. Appui maintenu : arrêt quand on relâche.
        if (holding && !(held & (KEY_L | KEY_R | KEY_TOUCH))) {
            if (osGetTime() - pressedAt > 450) mic::finish();
            holding = false;
        }
        if (held & (KEY_CPAD_UP | KEY_DUP)) ui::scrollTop(5);
        if (held & (KEY_CPAD_DOWN | KEY_DDOWN)) ui::scrollTop(-5);

        if (v.busy || v.recording || audio::playing()) idle = 0;
        if (prefs.dim && idle > 60 * 45 && !v.linking) backlight(false);
        ui::draw(v);
    }

    LOG("arret");
    backlight(true);
    aptUnhook(&hook);
    s_cancel = true;
    if (th) {
        {
            Guard g;
            s_jobs.clear();
            s_jobs.push_back({Job::Quit, "", ""});
        }
        LightEvent_Signal(&s_wake);
        threadJoin(th, U64_MAX);  // au pire, attend la fin de la requête en cours
        threadFree(th);
    }
    mic::shutdown();
    player::shutdown();
    audio::shutdown();
    avs::shutdown();
    net::shutdown();
    sslcExit();
    if (R_SUCCEEDED(soc)) socExit();
    gfx::shutdown();
    logx::shutdown();
    romfsExit();
    gfxExit();
    return 0;
}
