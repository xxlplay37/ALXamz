// Client Alexa pour 3DS (non officiel, sans PC).
// Trois threads : interface (ici), réseau (worker) et micro (mic.cpp).
#include "amazon.h"
#include "audio.h"
#include "avs.h"
#include "card.h"
#include "feeds.h"
#include "gfx.h"
#include "images.h"
#include "lang.h"
#include "log.h"
#include "mic.h"
#include "music.h"
#include "net.h"
#include "platform.h"
#include "player.h"
#include "prefs.h"
#include "recipe.h"
#include "smart.h"
#include "sync.h"
#include "ui.h"
#include "util.h"
#include "weblink.h"

#include <3ds.h>
#ifdef PC_APP
#include "remote.h"
#include "window.h"
constexpr bool IS_PC = true;
#else
constexpr bool IS_PC = false;
#endif
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <dirent.h>
#include <malloc.h>
#include <string>
#include <vector>

namespace {
constexpr const char* HERE = "3ds";  // faux numéro de série : Alexa répond directement sur la console

struct Job {
    enum Kind { Connect, Link, Unlink, Switch, Add, Sync, Text, Voice, DropAlert, Event, Meta, Account, Quit } kind;
    std::string data;    // Text : phrase ; Voice : PCM 16 kHz ; DropAlert : jeton ; Event : JSON ; Meta : adresse du son ; Switch : numéro du compte ; Sync : code affiché par la 3DS, puis son adresse si elle est connue
    std::string serial;  // appareil visé ; Event : « Interface.Nom » ; Meta : origine, titre, artiste, clé (une par ligne)
    std::vector<std::string> args = {};  // Account : opération, puis ses paramètres
};

bool quiet(Job::Kind k) { return k == Job::Event || k == Job::DropAlert || k == Job::Meta || k == Job::Account; }  // sans animation d'attente

LightLock s_lock;   // protège s_jobs, s_out et s_state
LightEvent s_wake;  // nouvelle tâche
std::deque<Job> s_jobs;
std::deque<Bubble> s_out;
// Contenu des pages Maison, Listes, Routines et Skills
struct AccountData {
    std::vector<HomeDevice> home;
    std::vector<ListInfo> lists;
    std::vector<ListItem> items;
    std::string listId, listName;
    std::vector<Routine> routines;
    std::vector<Skill> skills;
    std::vector<RecipeRef> recipes;     // résultats de la dernière recherche
    std::string dish;
    std::vector<NewsItem> news;
    int newsCat = 0;
    std::vector<CalEvent> events;
    Forecast forecast;
    std::vector<RadioHit> found;
    bool searching = false;
    bool hasCalendar = false;
    long long at[ui::PageCount] = {0};  // dernière lecture, 0 : jamais
    bool loading[ui::PageCount] = {false};
    std::string err[ui::PageCount];
};

struct Shared {
    std::string status = "Démarrage...", link;
    bool busy = true, linking = false, linked = false, voiceKey = false;
    std::string city;     // ville pour la météo
    bool expect = false;  // Alexa vient de poser une question : rouvrir le micro
    bool dialog = false;  // une conversation est en cours (skill, question d'Alexa)
    std::string speech;   // phrase d'Alexa à confirmer une fois lue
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
    std::string amazonPage = "amazon.fr";
    AccountData acc;
    bool saysAlexa = false;  // la réponse en cours contient le mot « Alexa »
    int accVersion = 0;
    std::vector<LyricLine> lyrics;
    std::string lyricsKey;    // morceau concerné par `lyrics`
    int lyricsVersion = 0;
    int openPage = -1;        // page à ouvrir après une demande (« les infos »)
    Recipe recipe;            // dernière recette chargée
    int recipeVersion = 0;
    int nowVersion = 0, cardVersion = 0;
    std::string nowKey;       // morceau concerné par `now` ; vide : donné par Alexa pour le morceau en cours
    long long metaAgainAt = 0;
    std::string diag = "Aucune demande pour l'instant.";
    std::string heard;        // phrase comprise par Alexa, pour remplacer « (message vocal) »
    std::vector<std::pair<long long, long long>> newTimers;  // échéance et durée, en ms
    std::vector<bool> newIsAlarm;
    std::vector<std::string> newLabels;   // texte d'un rappel
    std::vector<std::string> newNotes;    // notes dictées
    std::vector<std::string> dropNotes;   // notes à supprimer
    std::vector<std::string> notes;       // copie des notes, pour retrouver celle dont on parle
    bool notesOpen = false;               // la page Notes est à l'écran
    bool cancelTimers = false, cards = true;
    std::vector<SavedProfile> profiles;  // comptes enregistrés
    int profile = 0, profilesVersion = 0;
    std::string linkCode;     // code de synchronisation affiché sur la 3DS
    bool reload = false;      // fichiers personnels reçus : à relire
    bool choose = false;      // demande l'écran de choix du compte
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
    if (!quiet(j.kind)) s_state.busy = true;
    s_jobs.push_back(std::move(j));
    LightEvent_Signal(&s_wake);
}
std::atomic<bool> s_mute{false};  // réponses écrites seulement
bool speak(const std::vector<std::string>& mp3) { return s_mute || audio::play(mp3); }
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

// Minuteurs lancés par la console d'après une phrase. Amazon peut signaler le même un peu plus tard, avec une heure
// décalée de quelques secondes : on ne garde que celui de la console.
struct Claim { long long due, total, at; };
std::vector<Claim> s_claims;  // thread réseau seulement

void dropDoubles()
{
    const long long now = platform::nowMs();
    for (size_t i = s_claims.size(); i-- > 0;)
        if (now > s_claims[i].due + 180000) s_claims.erase(s_claims.begin() + i);
    for (size_t i = s_alerts.size(); i-- > 0;)
        for (auto& c : s_claims)
            if (s_alerts[i].type != "REMINDER" && smart::sameTimer(c.due, c.total, s_alerts[i].dueMs, s_alerts[i].totalMs, now - c.at)) {
                LOG("minuteur : double envoye par Amazon, ignore");
                s_alerts.erase(s_alerts.begin() + i);
                break;
            }
}

// left : temps restant à partir de `from`
void startLocal(long long from, long long left, bool alarm, const std::string& label = "")
{
    LOG("minuteur : %lld s, lance par la console", left / 1000);
    s_claims.push_back({from + left, left, platform::nowMs()});
    Guard g;
    s_state.newTimers.push_back({from + left, left});
    s_state.newIsAlarm.push_back(alarm || !label.empty());
    s_state.newLabels.push_back(label);
}

void publish(Amazon& az)
{
    dropDoubles();
    Guard g;
    s_state.linked = az.linked();
    s_state.amazonPage = az.cfg.amazonPage;
    if (s_state.acc.hasCalendar != !az.cfg.ical.empty()) {
        s_state.acc.hasCalendar = !az.cfg.ical.empty();
        s_state.acc.at[ui::Calendar] = 0;
        s_state.accVersion++;
    }
    s_state.voiceKey = !az.cfg.sttKey.empty();
    s_state.devices = az.devices;
    s_state.preferred = az.cfg.lastDevice;
    s_state.alerts = s_alerts;
    s_state.version++;
}

void listProfiles(Amazon& az)
{
    auto p = Amazon::profiles();
    Guard g;
    s_state.profiles = p;
    s_state.profile = az.linked() ? az.slot : 0;
    s_state.profilesVersion++;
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
    {   // le nom et l'abonnement se lisent en silence
        Guard g;
        if (s_jobs.empty()) s_state.busy = false;
    }
    publish(az);
    az.refreshProfile(false);
    listProfiles(az);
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
    weblink::Result r = weblink::run(az, s_cancel, err, IS_PC ? nullptr : +[](const std::string& code) {
        Guard g;
        s_state.linkCode = code;
    });
    {
        Guard g;
        s_state.linking = false;
        s_state.linkCode.clear();
    }
    if (r == weblink::Result::Synced) {
        avs::shutdown();  // le PC prend le relais : deux appareils sur la même ligne se couperaient la parole
        say(Bubble::Info, "PC synchronisé. Il peut maintenant marcher sans la 3DS.");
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

// Tout ce qui appartient au compte précédent disparaît.
void leaveAccount()
{
    avs::shutdown();
    s_alerts.clear();
    s_claims.clear();
    Guard g;
    s_state.acc = AccountData();
    s_state.accVersion++;
    s_state.dialog = s_state.expect = false;
}

// Images : téléchargées après la réponse, sans bloquer une nouvelle demande.
enum { CARD_PIC = 0, SONG_PIC = 6, DISH_PIC = 7, PHOTO_PIC = 8, AVATAR_PIC = 9, PIC_COUNT = AVATAR_PIC + MAX_PROFILES };  // 0 à 8 : mêmes numéros que View::pic
images::Source picture(const std::string& url, int w, int h, int radius)
{
    images::Source s;
    s.url = url;
    s.w = w;
    s.h = h;
    s.r = IS_PC ? 0 : radius;  // sur PC, les coins sont arrondis au moment de dessiner
    return s;
}
void loadPicture(int slot, const std::string& url, int w, int h, int radius) { images::fetch(slot, picture(url, w, h, radius)); }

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
            s_state.nowKey.clear();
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
        for (size_t i = 0; i < 5; i++) loadPicture(1 + i, i < r.card.days.size() ? r.card.days[i].image : "", 40, 36, 0);
    }
    if (r.playing.any) {
        loadPicture(6, r.playing.image, 150, 150, 16);
    }
}

// Ajoute les minuteurs et alarmes que le compte Amazon attribue à cette 3DS.
bool importNotices(Amazon& az)
{
    bool found = false;
    for (auto& n : az.notices()) {
        const long long due = platform::nowMs() + n.leftMs;
        bool known = false;
        for (auto& a : s_alerts) known = known || a.token == n.id || std::llabs(a.dueMs - due) < 10000;
        if (known) continue;
        avs::Alert a;
        a.token = n.id;
        a.type = n.type;
        a.dueMs = due;
        a.totalMs = n.leftMs;
        s_alerts.push_back(a);
        found = true;
    }
    if (found) {
        LOG("minuteur : trouve dans le compte");
        publish(az);
    }
    return found;
}

// Conversation en cours ou finie, d'après la dernière réponse.
void follow(const avs::Reply& r)
{
    Guard g;
    s_state.dialog = r.expectSpeech;
    if (!r.expectSpeech) return;
    s_state.expect = true;
    s_state.speech = r.speech;
}

int s_spoken = 0;  // réponses arrivées toutes seules

// Traite ce qu'Alexa envoie d'elle-même (minuteur juste après sa phrase, alarme supprimée, morceau suivant...).
bool listenIdle(Amazon& az)
{
    avs::Reply r;
    int volume;
    {
        Guard g;
        volume = s_state.volume;
    }
    const int before = volume;
    if (!avs::idle(az, s_alerts, volume, r)) return false;
    if (volume != before) {
        Guard g;
        s_state.volume = volume;
    }
    deliver(r);
    if (!r.mp3.empty()) speak(r.mp3);
    if (!r.text.empty()) say(Bubble::Alexa, r.text);
    if (!r.mp3.empty() || r.expectSpeech) {
        follow(r);
        s_spoken++;
    }
    if (!r.plays.empty()) s_spoken++;
    publish(az);
    if (r.playing.any) loadPicture(6, r.playing.image, 150, 150, 16);
    return r.alerts || (r.checkTimers && importNotices(az));
}

bool findRecipe(const std::string& dish, bool listOnly);

#define CITY_FILE DATA_DIR "/ville.txt"
void saveCity(const std::string& city)
{
    {
        Guard g;
        s_state.city = city;
        s_state.acc.at[ui::Weather] = 0;
    }
    if (FILE* f = fopen(CITY_FILE, "w")) {
        fprintf(f, "%s\n", city.c_str());
        fclose(f);
    }
}
void loadCity()
{
    char l[200] = "";
    if (FILE* f = fopen(CITY_FILE, "r")) {
        if (!fgets(l, sizeof(l), f)) l[0] = 0;
        fclose(f);
    }
    s_state.city = trim(l);
}

// Un minuteur a été demandé, mais Alexa ne l'a pas envoyé avec sa réponse.
void findTimer(Amazon& az, const std::string& asked, const std::string& answer)
{
    for (int i = 0; i < 25; i++) {  // il arrive souvent juste après
        if (listenIdle(az)) return;
        platform::sleepMs(100);
    }
    if (smart::cancelsTimer(asked) || (asked.empty() && smart::cancelsTimer(answer))) {
        Guard g;
        s_state.cancelTimers = true;
        return;
    }
    if (importNotices(az)) return;
    // Dernier recours : la console le crée d'après la phrase.
    int sec = smart::timerSeconds(asked), min = smart::alarmMinutes(asked);
    if (!sec) sec = smart::timerSeconds(answer);
    if (min < 0) min = smart::alarmMinutes(answer);
    long long left = sec * 1000LL;
    if (!sec && min >= 0) {
        time_t t = time(nullptr);
        struct tm* m = gmtime(&t);
        int now = (m->tm_hour * 60 + m->tm_min) * 60 + m->tm_sec;
        left = ((min * 60 - now + 86400) % 86400) * 1000LL;
    }
    const std::string label = smart::reminderText(asked);
    if (!sec && min < 0 && !label.empty() && (sec = smart::durationIn(asked))) left = sec * 1000LL;  // « rappelle-moi de... dans 10 minutes »
    if (left > 0) startLocal(platform::nowMs(), left, !sec, label);
}

// Demande directe : la voix d'Alexa sort de la 3DS. false si Amazon n'a pas donné de réponse.
bool askHere(Amazon& az, const std::string& text, const std::string& pcm, const std::string& skillId = "")
{
    status("Alexa réfléchit...");
    avs::Reply r;
    std::string err;
    int volume;
    bool wantCards, dialog;
    {
        Guard g;
        dialog = s_state.dialog;
        s_state.dialog = s_state.expect = false;
        volume = s_state.volume;
        wantCards = s_state.cards;
    }
    const int before = volume;
    bool ok = avs::ask(az, text, pcm, s_alerts, volume, r, err);
    if (volume != before) {
        Guard g;
        s_state.volume = volume;
    }
    if (!ok) {
        say(Bubble::Info, "Pas de réponse directe (" + err + ").");
        return false;
    }
    const long long repliedAt = platform::nowMs();
    if (net::serverNow()) az.markSent(net::serverNow() - 12000);  // l'historique ne doit pas ressortir une ancienne réponse
    remember(az, HERE);
    // Demande courte restée sans réponse pendant la musique : c'est « stop ». Utile pour les radios, qu'Amazon ne connaît pas.
    if (r.silent && pcm.size() < 32000 * 5 / 2) {
        Guard g;
        if (s_state.pState == "PLAYING") r.stopMusic = true;
    }
    // Nom de skill mal compris : on la lance par son identifiant, et la réponse arrive toute seule.
    if (!skillId.empty() && !r.expectSpeech && r.plays.empty() && smart::refused(r.text)) {
        const int before = s_spoken;
        std::string e;
        if (az.launchSkill(skillId, e))
            for (int i = 0; i < 70; i++) {
                listenIdle(az);
                if (s_spoken != before) return true;
                platform::sleepMs(100);
            }
    }
    deliver(r);
    if (r.alerts) publish(az);
    audio::setVolume(volume / 100.0f);
    {
        Guard g;
        s_state.saysAlexa = r.text.empty() || normalizeCommand("- " + r.text).find("alexa") != std::string::npos;
    }
    bool sound = !r.mp3.empty() && speak(r.mp3);
    follow(r);
    if (!r.text.empty()) say(Bubble::Alexa, r.text);
    else if (r.mp3.empty() && r.alerts) say(Bubble::Alexa, "C'est noté.");
    else if (r.mp3.empty() && r.plays.empty() && r.card.kind == Card::None) say(Bubble::Alexa, "C'est fait.");
    if (!r.mp3.empty() && !sound) say(Bubble::Info, "Réponse reçue, mais le son ne marche pas.");
    {   // La suite se fait en silence : une nouvelle question reste possible tout de suite.
        Guard g;
        if (s_jobs.empty()) s_state.busy = false;
    }

    std::string asked = text, answer = r.text, source = text.empty() ? "" : "clavier";
    // À la voix, Amazon ne dit pas toujours ce qu'il a compris. Avec une clé vocale, on le sait tout de suite.
    if (asked.empty() && !az.cfg.sttKey.empty()) {
        std::string h, e;
        if (az.transcribe(pcmToWav(pcm, 16000), h, e)) {
            asked = normalizeCommand(h);
            source = "clé vocale";
            Guard g;
            s_state.heard = asked;
        }
    }
    if (r.checkTimers) importNotices(az);
    bool timerDone = r.alerts, sure = false;
    // Alexa annonce le minuteur mais ne l'envoie pas à la 3DS : la console le lance elle-même, à partir de cette phrase.
    const int said = timerDone || (!asked.empty() && !smart::aboutTimer(asked)) ? 0 : smart::timerFromAnswer(answer, sure);
    auto startTimer = [&](int sec) { startLocal(repliedAt, sec * 1000LL, false); };
    auto cancelled = [&]() {
        if (smart::aboutNotes(asked)) return false;  // « supprime la note rappel dentiste »
        if (!smart::cancelsTimer(asked) && !smart::cancelsTimer(answer)) return false;
        s_alerts.clear();
        publish(az);
        Guard g;
        s_state.cancelTimers = true;
        return true;
    };
    if (said && (sure || smart::aboutTimer(asked))) {
        startTimer(said);
        timerDone = true;
    }
    if (!timerDone) timerDone = cancelled();
    if (!timerDone && smart::aboutTimer(asked) && !smart::aboutNotes(asked)) {  // phrase inconnue : on attend l'historique avant de décider
        findTimer(az, asked, answer);
        timerDone = true;
    }
    if (asked.empty() || (answer.empty() && !r.mp3.empty())) {  // phrase comprise et réponse écrite, dans l'historique
        Device self;
        self.serial = az.cfg.deviceSerial;
        std::string h, a;
        if (az.readHistory(self, text, answer.empty() && !r.mp3.empty(), h, a)) {
            if (asked.empty() && !h.empty()) {
                asked = normalizeCommand(h);
                source = "historique Amazon";
                Guard g;
                s_state.heard = asked;
            }
            if (answer.empty() && !a.empty()) say(Bubble::Alexa, answer = a);
        } else if (answer.empty() && sound)
            say(Bubble::Alexa, "(réponse vocale)");
    }
    LOG("suite: phrase connue %d, reponse ecrite %d, carte %d, minuteur %d", !asked.empty(), !answer.empty(), r.card.kind, r.alerts);
    if (!timerDone) timerDone = cancelled();
    if (!timerDone && said && asked.empty()) {  // une durée toute seule, question inconnue : très probablement un minuteur
        startTimer(said);
        timerDone = true;
    }
    auto about = [](const std::string& s, std::initializer_list<const char*> l) {
        const std::string q = normalizeCommand(s);
        for (auto k : l)
            if (q.find(k) != std::string::npos) return true;
        return false;
    };
    std::string dish = recipe::wanted(asked, true);
    if (dish.empty() && asked.empty()) dish = recipe::wanted(answer);
    const bool weather = smart::aboutWeather(asked) || about(answer, {" degrés"}), wantsRecipe = !dish.empty() || about(asked, {"recette", "cuisiner"});
    // Dans une skill (Akinator, quiz...), pas de fiche ni de page ouverte par erreur. Une vraie question garde toujours son affichage,
    // même quand Alexa termine par « Voulez-vous... ? ».
    const std::string typed = normalizeCommand(asked);
    bool opener = false;
    for (auto k : {"ouvre ", "lance ", "démarre ", "joue ", "active "}) opener = opener || typed.compare(0, strlen(k), k) == 0;
    const bool clear = weather || wantsRecipe || !smart::subject(asked).empty() || about(asked, {"les infos", "actualité", "les nouvelles", "gros titres", "agenda", "calendrier", "rendez-vous", "mon programme"});
    dialog = opener || ((dialog || r.expectSpeech) && !clear);
    {   // Notes : enregistrées ici, d'après la phrase ou la réponse d'Alexa
        static long long recent = -1000000;  // dernière fois qu'on a parlé des notes : « supprime-la » suffit
        static long long waiting = 0;  // « prends une note » sans texte : la phrase suivante est la note
        std::string note;
        std::vector<std::string> notes;
        std::vector<int> which;
        bool shown;
        {
            Guard g;
            notes = s_state.notes;
            shown = s_state.notesOpen;
        }
        const bool open = platform::nowMs() - waiting < 60000;
        waiting = 0;
        const bool wants = smart::wantsNote(asked, note);
        const bool drops = !wants && (!open || smart::aboutNotes(asked)) && smart::dropsNote(asked, notes, shown || platform::nowMs() - recent < 120000, which);
        if (wants) {
            if (note.empty()) waiting = platform::nowMs();
        } else if (drops) {
        } else if (open && !asked.empty()) note = about(asked, {"annule", "stop", "laisse tomber"}) ? "" : smart::tidyNote(asked);
        if (note.empty() && !drops) note = smart::noteInAnswer(answer);
        if (note.empty() && !drops && smart::asksForNote(answer)) waiting = platform::nowMs();
        if (!note.empty()) {
            {
                Guard g;
                s_state.newNotes.push_back(note);
            }
            LOG("note : enregistree, %u caracteres", (unsigned)note.size());
            say(Bubble::Info, "Note enregistrée : " + note);
            recent = platform::nowMs();
        } else if (drops) {
            LOG("note : %u a supprimer", (unsigned)which.size());
            if (which.empty()) say(Bubble::Info, notes.empty() ? "Aucune note à supprimer." : "Je ne trouve pas cette note.");
            else if (which.size() == 1) say(Bubble::Info, "Note supprimée : " + notes[which[0]]);
            else say(Bubble::Info, std::to_string(which.size()) + " notes supprimées.");
            recent = -1000000;  // « annule ça » ne doit pas en effacer une autre
            Guard g;
            for (int i : which) s_state.dropNotes.push_back(notes[i]);
            if (!notes.empty()) s_state.openPage = ui::Notes;
        } else if (smart::showsNotes(asked)) {
            recent = platform::nowMs();
            Guard g;
            s_state.openPage = ui::Notes;
        }
        dialog = dialog || wants || drops || !note.empty();  // ni minuteur ni fiche d'après le texte d'une note
    }
    if (dialog) timerDone = true;
    if (!timerDone && (smart::aboutTimer(asked) || smart::aboutTimer(answer))) findTimer(az, asked, answer);
    else if (!timerDone && asked.empty() && answer.empty()) {  // on ne sait pas de quoi il s'agit : on vérifie quand même
        for (int i = 0; i < 10 && !timerDone; i++) {
            timerDone = listenIdle(az);
            platform::sleepMs(100);
        }
        if (!timerDone) timerDone = importNotices(az);
        static bool told = false;
        if (!timerDone && !told && az.cfg.sttKey.empty()) {
            told = true;
            say(Bubble::Info, "Astuce : Amazon ne me dit pas ce que tu demandes à la voix. Pour les minuteurs vocaux et les images, ajoute une clé vocale gratuite (Réglages, Compte) ou écris ta demande.");
        }
    }
    if (!dialog) {   // « les infos », « mon agenda » : la page s'ouvre pendant qu'Alexa répond
        Guard g;
        if (about(asked, {"les infos", "actualité", "les nouvelles", "gros titres"})) s_state.openPage = ui::News;
        else if (about(asked, {"agenda", "calendrier", "rendez-vous", "mon programme"}) && s_state.acc.hasCalendar) s_state.openPage = ui::Calendar;
    }
    if (dialog) dish.clear();
    const bool cooking = wantCards && !dish.empty() && findRecipe(dish, false);
    if (!cooking && !dialog && wantCards && wantsRecipe) {  // plat inconnu ou non précisé : la page Recettes propose des idées
        Guard g;
        s_state.openPage = ui::Recipes;
    }
    if (!cooking && wantCards && r.card.kind == Card::None && r.plays.empty() && !dialog) {
        std::string home;
        {
            Guard g;
            home = s_state.city;
        }
        if (smart::makeCard(asked, answer, r.card, home)) {
            avs::Reply only;
            only.card = r.card;
            deliver(only);
            if (r.card.kind == Card::Weather && home.empty() && smart::cityOf(asked, "").empty()) saveCity(r.card.title);  // Alexa a donné la ville d'ici
        } else if (smart::aboutWeather(asked) && home.empty()) {
            say(Bubble::Info, IS_PC ? "Indique ta ville dans la page Météo pour voir les prévisions." : "Précise la ville pour voir la fiche météo.");
            Guard g;
            if (IS_PC) s_state.openPage = ui::Weather;
        }
    }
    loadPictures(r);
    {
        auto yes = [](bool b) { return b ? "oui" : "non"; };
        std::string d = std::string("Demande : ") + (text.empty() ? "à la voix" : "au clavier") + "\nPhrase connue : " + (asked.empty() ? "non" : source) + "\nRéponse écrite : " + (answer.empty() ? "non" : "« " + answer.substr(0, 120) + " »") + "\nMinuteur compris : " + (said ? std::to_string(said) + " s" : "non") +
                        "\nVoix reçue : " + yes(!r.mp3.empty()) + "\nMinuteur envoyé par Alexa : " + yes(r.alerts) + "\nMinuteurs en cours (Alexa) : " + std::to_string(s_alerts.size()) +
                        "\nFiche : " + yes(r.card.kind != Card::None) + "\nMusique : " + std::to_string(r.plays.size()) + ", infos " + yes(r.playing.any) + "\nAlexa attend une suite : " + yes(r.expectSpeech) + "\nClé vocale : " + yes(!az.cfg.sttKey.empty());
        Guard g;
        s_state.diag = d;
    }
    return true;
}

// Titre, artiste et pochette du morceau en cours.
void doMeta(Amazon& az, const Job& j)
{
    std::vector<std::string> a;
    for (size_t p = 0; p <= j.serial.size();) {
        size_t e = std::min(j.serial.find('\n', p), j.serial.size());
        a.push_back(j.serial.substr(p, e - p));
        p = e + 1;
    }
    a.resize(4);
    const int origin = atoi(a[0].c_str());
    music::Song s;
    bool web, search = true;
    {
        Guard g;
        web = s_state.cards;
    }
    if (origin == player::File) music::fromFile(j.data, s);
    else if (origin == player::Radio) {
        if (web && music::fromRadioFrance(j.data, net::serverNow(), s)) search = s.info.provider == "song";
        else s.info.any = music::splitTitle(a[1], s.info.sub, s.info.title);
    } else if (origin == player::Alexa) {
        s.info.title = a[1];
        s.info.sub = a[2];
        s.info.any = !a[1].empty();
        if (!s.info.any) az.nowPlaying(s.info);
    }
    if (web && search && s.info.any && s.cover.empty()) music::complete(s.info);
    {
        Guard g;
        s_state.metaAgainAt = s.againInMs ? platform::nowMs() + s.againInMs : 0;
        if (s.info.any) {
            s_state.now = s.info;
            s_state.nowKey = a[3];
            s_state.nowVersion++;
        }
    }
    images::Source art = picture(web && s.info.any ? s.info.image : "", 150, 150, 16);
    art.data = s.cover;  // pochette contenue dans le fichier
    images::fetch(SONG_PIC, art);
}

void doText(Amazon& az, const std::string& raw, const std::string& serial, const std::string& skillId = "")
{
    std::string text = normalizeCommand(raw), err;
    if (text.empty()) return;
    if (serial == HERE) {
        if (askHere(az, text, "", skillId)) return;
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
    if (!r.mp3.empty()) speak(r.mp3);
    if (!r.text.empty() && !r.mp3.empty()) say(Bubble::Alexa, r.text);
    if (r.expectSpeech || j.serial == "SpeechRecognizer.ExpectSpeechTimedOut") follow(r);
    loadPictures(r);
}

// Pages du compte. args[0] : « load » + numéro de page, ou une action.
// Cherche un plat et ouvre la première recette complète. listOnly : montre seulement la liste des résultats.
bool findRecipe(const std::string& dish, bool listOnly)
{
    std::vector<RecipeRef> found;
    std::string err;
    bool ok = recipe::search(dish, found, err);
    {
        Guard g;
        AccountData& a = s_state.acc;
        a.recipes = found;
        a.dish = dish;
        a.err[ui::Recipes] = err;
        a.loading[ui::Recipes] = false;
        s_state.accVersion++;
    }
    if (listOnly) return ok;
    Recipe r;
    for (size_t i = 0; ok && i < found.size() && i < 3; i++)
        if (recipe::load(found[i].page, r, err)) {
            {
                Guard g;
                s_state.recipe = r;
                s_state.recipeVersion++;
            }
            loadPicture(7, r.image, 150, 180, 14);
            return true;
        }
    return false;
}

void doAccount(Amazon& az, const Job& j)
{
    const std::string& op = j.args[0];
    if (op == "search") {
        findRecipe(j.args[1], true);
        return;
    }
    if (op == "recipe") {
        Recipe r;
        std::string e;
        bool ok = recipe::load(j.args[1], r, e);
        {
            Guard g;
            s_state.acc.loading[ui::Recipes] = false;
            s_state.accVersion++;
            if (ok) {
                s_state.recipe = r;
                s_state.recipeVersion++;
            }
        }
        if (ok) loadPicture(7, r.image, 150, 180, 14);
        else say(Bubble::Info, e);
        return;
    }
    if (op == "avatar" || op == "prime") {
        if (op == "avatar") {
            az.cfg.photo = j.args[1];
            az.save();
        } else az.refreshProfile(true);
        listProfiles(az);
        return;
    }
    if (op == "radios") {
        std::vector<RadioHit> found;
        std::string e;
        if (!smart::radios(j.args[1], found, e)) say(Bubble::Info, e);
        Guard g;
        s_state.acc.found = found;
        s_state.acc.searching = false;
        s_state.accVersion++;
        return;
    }
    if (op == "lyrics") {  // args : clé du morceau, artiste, titre, durée
        std::vector<LyricLine> l;
        feeds::lyrics(j.args[2], j.args[3], atoll(j.args[4].c_str()), l);
        Guard g;
        s_state.lyrics = l;
        s_state.lyricsKey = j.args[1];
        s_state.lyricsVersion++;
        return;
    }
    if (op == "read") {  // « Simon dit » : Alexa répète la phrase, avec sa voix
        avs::Reply r;
        std::string e;
        int volume;
        {
            Guard g;
            volume = s_state.volume;
            s_state.saysAlexa = false;
        }
        if (!avs::ask(az, "simon dit " + j.args[1], "", s_alerts, volume, r, e) || r.mp3.empty()) say(Bubble::Info, "Alexa n'a pas pu lire l'étape.");
        else audio::play(r.mp3);
        return;
    }
    if (op == "cart") {
        std::vector<ListInfo> l;
        std::string e;
        int done = 0;
        if (az.lists(l, e) && !l.empty()) {
            size_t k = 0;
            for (size_t i = 0; i < l.size(); i++)
                if (normalizeCommand(l[i].name).find("course") != std::string::npos || normalizeCommand(l[i].name).find("shop") != std::string::npos) k = i;
            for (size_t i = 1; i < j.args.size(); i++) {
                if (!az.listAdd(l[k].id, j.args[i], e)) break;
                done++;
            }
        }
        say(Bubble::Info, done ? std::to_string(done) + " ingrédients ajoutés à ta liste de courses." : "Ajout impossible. " + e);
        Guard g;
        s_state.acc.at[ui::Lists] = s_state.acc.at[ui::Items] = 0;
        return;
    }
    auto arg = [&](size_t i) { return i < j.args.size() ? j.args[i] : std::string(); };
    AccountData d;
    {
        Guard g;
        d = s_state.acc;
    }
    std::string err;
    int page = -1;
    bool ok = true;
    if (op == "load") page = atoi(arg(1).c_str());
    else if (op == "home") {
        for (auto& h : d.home)
            if (h.id == arg(1)) ok = az.homeSet(h, arg(2), arg(3), err);
        if (!ok) page = ui::House;  // on relit l'état réel
    } else if (op == "discover") {
        ok = az.homeDiscover(err);
        if (ok) say(Bubble::Info, "Recherche d'appareils lancée. Reviens sur Maison dans une minute.");
    } else if (op == "add") {
        ok = az.listAdd(d.listId, arg(1), err);
        page = ui::Items;
    } else if (op == "check" || op == "delete" || op == "clean") {
        // On relit la liste avant d'agir : Amazon refuse une modification faite sur une ancienne version.
        ok = az.listItems(d.listId, d.items, err);
        const std::vector<ListItem> items = d.items;
        for (auto& it : items) {
            if (!ok) break;
            if (op == "clean" ? it.done : it.id == arg(1)) ok = op == "check" ? az.listCheck(d.listId, it, arg(2) == "1", err) : az.listDelete(d.listId, it, err);
        }
        page = ui::Items;
    } else if (op == "routine") {
        for (auto& r : d.routines)
            if (r.id == arg(1)) {
                ok = az.runRoutine(r, err);
                if (ok) say(Bubble::Info, "Routine « " + r.name + " » lancée.");
            }
    }
    if (!ok) say(Bubble::Info, err.empty() ? "Amazon a refusé la demande." : err);
    if (page < 0) return;
    err.clear();
    if (page == ui::House) ok = az.homeDevices(d.home, err);
    if (page == ui::Lists) ok = az.lists(d.lists, err);
    if (page == ui::Items) ok = az.listItems(d.listId, d.items, err);
    if (page == ui::Routines) ok = az.routines(d.routines, err);
    if (page == ui::Skills) ok = az.skills(d.skills, err);
    if (page == ui::Weather) {
        std::string city;
        {
            Guard g;
            city = s_state.city;
        }
        ok = smart::forecast(city, d.forecast, err);
    }
    if (page == ui::News) ok = feeds::news(d.newsCat, d.news, err);
    if (page == ui::Calendar && !az.cfg.ical.empty()) {
        // Fuseau : écart entre l'heure de la console (locale) et celle d'Internet (UTC), arrondi au quart d'heure.
        const long long local = time(nullptr), utc = net::serverNow() / 1000;
        const int offset = utc ? (int)((local - utc + (local > utc ? 450 : -450)) / 900) * 900 : 3600;
        ok = feeds::calendar(az.cfg.ical, local, offset, d.events, err);
    }
    Guard g;
    AccountData& a = s_state.acc;
    if (ok && page == ui::House) a.home = d.home;
    if (ok && page == ui::Lists) a.lists = d.lists;
    if (ok && page == ui::Items && a.listId == d.listId) a.items = d.items;
    if (ok && page == ui::Routines) a.routines = d.routines;
    if (ok && page == ui::Skills) a.skills = d.skills;
    if (ok && page == ui::News && a.newsCat == d.newsCat) a.news = d.news;
    if (ok && page == ui::Calendar) a.events = d.events;
    if (page == ui::Weather) a.forecast = ok ? d.forecast : Forecast();
    a.err[page] = ok ? "" : err;
    a.at[page] = platform::nowMs();
    a.loading[page] = false;
    s_state.accVersion++;
}

// Version PC : reçoit les comptes et les fichiers personnels de la 3DS.
void doSync(Amazon& az, const std::string& typed)
{
    // « K7QF-3MPA » ou « K7QF-3MPA 192.168.1.20 »
    std::string code = trim(typed), host, err;
    size_t sp = code.find(' ');
    if (sp != std::string::npos && code.find('.', sp) != std::string::npos) {
        host = trim(code.substr(sp + 1));
        code = code.substr(0, sp);
    }
    if (pairing::cleanCode(code).size() != 8) {
        say(Bubble::Info, "Le code a 8 caractères. Il s'affiche sur la 3DS avec le QR code (SELECT).");
        return;
    }
    status("Recherche de la 3DS sur le Wi-Fi...");
    std::vector<std::string> hosts = host.empty() ? pairing::find(platform::localIp()) : std::vector<std::string>{host};
    if (hosts.empty()) {
        say(Bubble::Info, "3DS introuvable. Sur la 3DS, appuie sur SELECT et laisse le QR code affiché. Les deux appareils doivent être sur le même réseau. Tu peux aussi taper le code suivi de l'adresse, par exemple : ABCD-EFGH 192.168.1.20");
        return;
    }
    status("Synchronisation...");
    bool ok = false;
    for (auto& h : hosts) ok = ok || pairing::pull(h, code, err);
    if (!ok) {
        say(Bubble::Info, err);
        return;
    }
    leaveAccount();
    listProfiles(az);
    auto all = Amazon::profiles();
    {
        Guard g;
        s_state.reload = true;
        s_state.choose = all.size() > 1;
    }
    say(Bubble::Info, "Synchronisé avec ta 3DS : " + std::to_string(all.size()) + (all.size() > 1 ? " comptes." : " compte."));
    if (all.size() == 1) {
        az.load(all[0].slot);
        publish(az);
        doConnect(az);
    }
}

void worker(void*)
{
    Amazon az;
    az.interrupted = []() {
        Guard g;
        for (auto& j : s_jobs)
            if (!quiet(j.kind)) return true;
        return false;
    };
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
            s_state.busy = have && !quiet(j.kind);
            avs::setPlayer(s_state.pToken, s_state.pOffset, s_state.pState);
            if (!have) s_state.status = az.linked() ? "Prêt" : "Compte non relié";
        }
        if (!have) {
            // Entre deux demandes, on reste à l'écoute d'Alexa.
            if (LightEvent_WaitTimeout(&s_wake, 250000000LL)) listenIdle(az);
            continue;
        }
        switch (j.kind) {
        case Job::Connect: doConnect(az); break;
        case Job::Link: doLink(az); break;
        case Job::Switch:
            leaveAccount();
            az.load(atoi(j.data.c_str()));
            publish(az);
            listProfiles(az);
            doConnect(az);
            break;
        case Job::Sync: doSync(az, j.data); break;
        case Job::Add: {
            const int before = az.linked() ? az.slot : 0, slot = Amazon::freeSlot();
            const std::string key = az.cfg.sttKey;
            if (!slot) {
                say(Bubble::Info, "Six comptes au maximum. Déconnecte-en un d'abord.");
                break;
            }
            leaveAccount();
            az.load(slot);
            az.cfg.sttKey = key;  // la clé vocale sert à toute la console
            doLink(az);
            if (!az.linked() && before) {  // annulé : on revient au compte d'avant
                az.load(before);
                publish(az);
                doConnect(az);
            }
            listProfiles(az);
            Guard g;
            s_state.choose = !az.linked() && !s_state.profiles.empty();
            break;
        }
        case Job::Unlink: {
            leaveAccount();
            az.unlink();
            listProfiles(az);
            say(Bubble::Info, "Compte retiré de cette console.");
            Guard g;
            s_state.choose = !s_state.profiles.empty();
            break;
        }
        case Job::Text: doText(az, j.data, j.serial, j.args.empty() ? "" : j.args[0]); break;
        case Job::Voice: doVoice(az, j); break;
        case Job::DropAlert:
            for (size_t i = s_alerts.size(); i-- > 0;)
                if (s_alerts[i].token == j.data) s_alerts.erase(s_alerts.begin() + i);
            break;
        case Job::Event: doEvent(az, j); break;
        case Job::Account: doAccount(az, j); continue;
        case Job::Meta: doMeta(az, j); continue;  // rien d'autre à publier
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
        if (FILE* in = fopen(RADIO_FILE, "r")) {
            if (FILE* out = fopen(path, "w")) {
                char b[1024];
                size_t n;
                while ((n = fread(b, 1, sizeof(b), in)) > 0) fwrite(b, 1, n, out);
                fclose(out);
            }
            fclose(in);
        }
        f = fopen(path, "r");
        if (!f) f = fopen(RADIO_FILE, "r");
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
void saveRadios(const std::vector<Station>& r)
{
    if (FILE* f = fopen(DATA_DIR "/radios.txt", "w")) {
        for (auto& x : r) fprintf(f, "%s|%s\n", x.name.c_str(), x.url.c_str());
        fclose(f);
    }
}
std::vector<Station> loadFiles()
{
    std::vector<Station> r;
    const std::string music = platform::musicDir();
    if (DIR* d = opendir(music.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.size() < 5 || n[0] == '.' || r.size() >= 300) continue;
            std::string x = n.substr(n.size() - 4);
            for (char& c : x) c |= 32;
            if (x == ".mp3" || x == ".aac") r.push_back({n.substr(0, n.size() - 4), music + "/" + n});
        }
        closedir(d);
    }
    std::sort(r.begin(), r.end(), [](const Station& a, const Station& b) { return a.name < b.name; });
    return r;
}

// ---------------------------------------------------------------- Minuteurs créés sur la console (gardés si on quitte)
struct LocalTimer {
    std::string token;
    long long due = 0, total = 0;
    int alarm = 0;       // 1 : alarme à heure fixe
    std::string label = {};  // texte d'un rappel
    bool guess = false;  // créé d'après une phrase : effacé si Alexa envoie le sien
};
#define TIMER_FILE DATA_DIR "/minuteurs.txt"
void saveTimers(const std::vector<LocalTimer>& t)
{
    if (FILE* f = fopen(TIMER_FILE, "w")) {
        for (auto& x : t) fprintf(f, "%lld %lld %d %s\n", x.due, x.total, x.alarm, x.label.c_str());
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
    int alarm;
    char line[512];
    if (FILE* f = fopen(TIMER_FILE, "r")) {
        while (t.size() < 10 && fgets(line, sizeof(line), f)) {
            alarm = 0;
            int n = 0;
            if (sscanf(line, "%lld %lld %d%n", &due, &total, &alarm, &n) >= 2 && due > platform::nowMs() - 60000) t.push_back({timerToken(), due, total, alarm, n ? trim(line + n) : "", false});
        }
        fclose(f);
    }
    return t;
}

std::string askText(const char* hint, const char* ok, const std::string& initial)
{
    static SwkbdState kb;
    char buf[401] = "";
    swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, 200);
    swkbdSetHintText(&kb, lang::tr(hint).c_str());
    if (!initial.empty()) swkbdSetInitialText(&kb, initial.c_str());
    swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    swkbdSetButton(&kb, SWKBD_BUTTON_LEFT, lang::tr("Annuler").c_str(), false);
    swkbdSetButton(&kb, SWKBD_BUTTON_RIGHT, lang::tr(ok).c_str(), true);
    return swkbdInputText(&kb, buf, sizeof(buf)) == SWKBD_BUTTON_RIGHT ? buf : "";
}

// Langue choisie, ou celle de l'appareil.
void applyLanguage(const Prefs& p)
{
    int l = p.lang - 1;
#ifdef PC_APP
    if (l < 0) l = window::systemLanguage();
#else
    if (l < 0) {
        u8 sys = CFG_LANGUAGE_FR;
        if (R_SUCCEEDED(cfguInit())) {
            CFGU_GetSystemLanguage(&sys);
            cfguExit();
        }
        l = sys == CFG_LANGUAGE_FR ? lang::FR : sys == CFG_LANGUAGE_ES ? lang::ES : sys == CFG_LANGUAGE_DE ? lang::DE : sys == CFG_LANGUAGE_IT ? lang::IT : lang::EN;
    }
#endif
    lang::set(l);
    ui::languageChanged();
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

struct Idea { const char *title, *say; int icon; };
const Idea IDEAS[] = {{"Les infos du jour", "quelles sont les infos", 0xeb81}, {"La météo de demain", "quel temps fera-t-il demain", 0xe430}, {"Une blague", "raconte une blague", 0xe0b7}, {"Une recette", "donne-moi une recette de crêpes", 0xe56c},
                      {"Une histoire", "raconte-moi une histoire", 0xe0b7}, {"Le fait du jour", "quel est le fait du jour", 0xe8df}, {"Ce jour dans l'histoire", "que s'est-il passé aujourd'hui dans l'histoire", 0xe8df},
                      {"Mon agenda", "qu'est-ce que j'ai aujourd'hui", 0xe8df}, {"Mes commandes Amazon", "où sont mes commandes", 0xe8b6}, {"Mes notifications", "quelles sont mes notifications", 0xe855},
                      {"Pile ou face", "pile ou face", 0xea28}, {"Lancer un dé", "lance un dé", 0xea28}, {"Un quiz", "lance un quiz", 0xea28}, {"Chante une chanson", "chante une chanson", 0xe405},
                      {"Bruit de pluie", "joue des bruits de pluie", 0xe405}, {"Un compliment", "fais-moi un compliment", 0xe0b7}, {"Que sais-tu faire ?", "que sais-tu faire", 0xe8b6}};
struct Noise { const char *title, *url; int icon; };
const Noise AMBIENCE[] = {{"Pluie", "synth:pluie", 0xe798}, {"Vagues", "synth:vagues", 0xe1b8}, {"Vent", "synth:vent", 0xe2bd}, {"Feu de cheminée", "synth:feu", 0xe88a}, {"Bruit blanc", "synth:blanc", 0xe1b8}, {"Bruit brun", "synth:brun", 0xe1b8}};

std::vector<std::string> loadNotes()
{
    std::vector<std::string> v;
    char line[512];
    if (FILE* f = fopen(DATA_DIR "/notes.txt", "r")) {
        while (v.size() < 50 && fgets(line, sizeof(line), f))
            if (!trim(line).empty()) v.push_back(trim(line));
        fclose(f);
    }
    return v;
}
void saveNotes(const std::vector<std::string>& v)
{
    if (FILE* f = fopen(DATA_DIR "/notes.txt", "w")) {
        for (auto& x : v) fprintf(f, "%s\n", x.c_str());
        fclose(f);
    }
}

const char* const DISHES[] = {"Pâte à crêpe", "Gaufres", "Tiramisu", "Mousse au chocolat", "Quiche lorraine", "Lasagnes", "Pâtes à la carbonara", "Poulet basquaise"};
// Photos libres de Wikimedia Commons, pour la version PC
#define COMMONS "https://thumb.wikimedia.org/wikipedia/commons/thumb/"
const char* const DISH_PICS[] = {COMMONS "0/09/Crepes_dsc07085.jpg/500px-Crepes_dsc07085.jpg", COMMONS "e/e8/Waffles.png/500px-Waffles.png", COMMONS "5/58/Tiramisu_-_Raffaele_Diomede.jpg/500px-Tiramisu_-_Raffaele_Diomede.jpg",
                                 COMMONS "6/61/Lafare_-_Bistrot_de_Pays_6.jpg/500px-Lafare_-_Bistrot_de_Pays_6.jpg", COMMONS "0/0b/54._Quiche_lorraine.jpg/500px-54._Quiche_lorraine.jpg", COMMONS "b/ba/Lasagne_-_stonesoup.jpg/500px-Lasagne_-_stonesoup.jpg",
                                 COMMONS "3/33/Espaguetis_carbonara.jpg/500px-Espaguetis_carbonara.jpg", COMMONS "9/98/Poulet_basquaise_01.jpg/500px-Poulet_basquaise_01.jpg"};

std::vector<std::string> loadFavorites()
{
    std::vector<std::string> v;
    char line[256];
    if (FILE* f = fopen(DATA_DIR "/recettes.txt", "r")) {
        while (v.size() < 50 && fgets(line, sizeof(line), f))
            if (!trim(line).empty()) v.push_back(trim(line));
        fclose(f);
    }
    return v;
}
void saveFavorites(const std::vector<std::string>& v)
{
    if (FILE* f = fopen(DATA_DIR "/recettes.txt", "w")) {
        for (auto& x : v) fprintf(f, "%s\n", x.c_str());
        fclose(f);
    }
}

// Photos pour l'écran de repos : dossier « photos », puis celles prises avec la console.
std::vector<std::string> loadPhotos()
{
    std::vector<std::string> v;
    auto scan = [&](const std::string& dir) {
        std::vector<std::string> sub;
        DIR* d = opendir(dir.c_str());
        if (!d) return sub;
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            size_t p = n.rfind('.');
            std::string x = p == std::string::npos ? "" : n.substr(p);
            for (char& c : x)
                if (c >= 'A' && c <= 'Z') c += 32;
            if (p == std::string::npos) sub.push_back(dir + "/" + n);
            else if ((x == ".jpg" || x == ".jpeg" || x == ".png") && v.size() < 500) v.push_back(dir + "/" + n);
        }
        closedir(d);
        return sub;
    };
    for (auto& dir : platform::photoDirs())
        for (auto& d : scan(dir)) scan(d);
    return v;
}

const char* const POPULAR[] = {"Radio France", "TuneIn", "Philips Hue", "Allociné", "Météo France", "Marmiton", "RATP", "Akinator"};

int homeIcon(const std::string& c)
{
    if (c.find("LIGHT") != std::string::npos) return 0xe0f0;
    if (c.find("PLUG") != std::string::npos || c.find("SWITCH") != std::string::npos) return 0xf1d4;
    if (c.find("THERMO") != std::string::npos || c.find("TEMP") != std::string::npos) return 0xf076;
    if (c.find("LOCK") != std::string::npos) return 0xe897;
    if (c.find("TV") != std::string::npos || c.find("SCREEN") != std::string::npos) return 0xe333;
    if (c.find("ALEXA") != std::string::npos || c.find("SPEAKER") != std::string::npos) return 0xe32d;
    return 0xe63c;
}

// Contenu de la page affichée, quand c'est une liste.
void fillList(View& v, const AccountData& a, int page, const Skill& skill, bool cleaning, const std::vector<std::string>& favorites, const std::string& sleepText)
{
    ListPage& l = v.list;
    l.loading = a.loading[page];
    const std::string& err = a.err[page];
    auto row = [&](int icon, const std::string& title, const std::string& sub, ListRow::Look look, bool on = false) {
        ListRow w;
        w.icon = icon;
        w.title = title;
        w.sub = sub;
        w.look = look;
        w.on = on;
        l.rows.push_back(w);
    };
    if (!v.linked) l.empty = "Relie d'abord ton compte dans Réglages.";
    switch (page) {
    case ui::House:
        l.title = "Maison";
        l.button = "Détecter";
        for (auto& h : a.home) {
            row(homeIcon(h.category), h.name, !h.online ? "Hors ligne" : !h.info.empty() ? h.info : h.power ? (h.on ? "Allumé" : "Éteint") : "Lecture seule", h.power ? ListRow::Toggle : ListRow::Plain, h.on);
            l.rows.back().faded = !h.online;
            ListRow& w = l.rows.back();
            if (h.dim && h.power) w.value = h.bright < 0 ? 100 : h.bright;
            w.more = h.color || h.white || h.thermo;
            if (h.thermo && !h.power) w.look = ListRow::Arrow;
            if (h.thermo && h.target > 0) w.sub += (w.sub.empty() ? "" : " · ") + std::string("réglé sur ") + std::to_string((int)std::lround(h.target)) + "°";
            if (h.color) w.sub += " · couleurs";
            if (h.scene && !h.power) {
                w.icon = 0xea0b;
                w.sub = "Scène : toucher pour lancer";
                w.look = ListRow::Plain;
            }
        }
        if (v.linked) l.empty = !err.empty() ? err : "Aucun appareil connecté. Ajoute la skill de ta marque (Plus, Skills), puis touche Détecter.";
        break;
    case ui::Lists:
        l.title = "Listes";
        for (auto& x : a.lists) row(0xe6b1, x.name, std::to_string(x.count) + (x.count > 1 ? " éléments" : " élément"), ListRow::Arrow);
        if (v.linked) l.empty = !err.empty() ? err : "Aucune liste.";
        break;
    case ui::Items:
        l.title = a.listName;
        int done;
        done = 0;
        l.button = "Ajouter";
        for (auto& x : a.items) {
            row(0, x.name, "", ListRow::Check, x.done);
            l.rows.back().faded = x.done;
            done += x.done;
        }
        if (done) row(0xe872, cleaning ? "Appuie encore pour confirmer" : "Supprimer les éléments cochés (" + std::to_string(done) + ")", "", ListRow::Plain);
        l.empty = !err.empty() ? err : "Liste vide. Touche Ajouter.";
        break;
    case ui::Routines:
        l.title = "Routines";
        l.button = "Actualiser";
        for (auto& x : a.routines) row(0xea0b, x.name, x.phrase.empty() || x.phrase == x.name ? "Toucher pour lancer" : "« Alexa, " + x.phrase + " »", ListRow::Plain);
        if (v.linked) l.empty = !err.empty() ? err : "Aucune routine. Crée-les dans l'application Alexa du téléphone : elles apparaîtront ici.";
        break;
    case ui::Skills:
        l.title = "Skills";
        l.button = "Ajouter";
        for (auto& x : a.skills) row(0xe87b, x.name, "Activée", ListRow::Arrow);
        if (v.linked && !l.loading)
            for (auto p : POPULAR) row(0xe145, p, "Suggestion", ListRow::Arrow);
        break;
    case ui::SkillPage:
        l.title = skill.name;
        row(0xe037, "Ouvrir la skill", "« Alexa, ouvre " + smart::skillName(skill.name) + " »", ListRow::Arrow);
        if (skill.id.empty()) row(0xe145, "Activer", "« Alexa, active la skill " + smart::skillName(skill.name) + " »", ListRow::Arrow);
        row(0xe00a, skill.id.empty() ? "Voir sur Amazon" : "Connecter un compte", IS_PC ? "Ouvre la page de la skill" : "QR code vers la page de la skill", ListRow::Arrow);
        if (!skill.id.empty()) row(0xe872, "Désactiver", "Se fait aussi sur la page de la skill", ListRow::Arrow);
        break;
    case ui::Recipes:
        l.title = a.dish.empty() ? "Recettes" : a.dish;
        l.button = "Chercher";
        l.empty = err;
        if (!l.loading) {
            for (auto& x : a.recipes) {
                row(0xe56c, x.title, "", ListRow::Arrow);
                l.rows.back().image = x.image;
            }
            for (auto& x : favorites) row(0xe838, x.substr(x.find('/') + 1), "Favorite", ListRow::Arrow);
            if (a.recipes.empty())
                for (size_t i = 0; i < sizeof(DISHES) / sizeof(*DISHES); i++) {
                    row(0xe56c, DISHES[i], err.empty() ? "" : "Idée", ListRow::Arrow);
                    if (IS_PC) l.rows.back().image = DISH_PICS[i];
                }
            row(0xe00a, "Plus de recettes sur Marmiton", IS_PC ? "Ouvre le navigateur" : "QR code pour ton téléphone", ListRow::Arrow);
        }
        break;
    case ui::News:
        l.title = feeds::NEWS[a.newsCat].name;
        l.button = "Rubrique";
        for (auto& x : a.news) {
            row(0xeb81, x.title, x.body, ListRow::Plain);
            l.rows.back().image = x.image;
        }
        l.empty = err.empty() ? "Aucune actualité." : err;
        break;
    case ui::Calendar: {
        l.title = "Calendrier";
        l.button = a.hasCalendar ? "Actualiser" : "Configurer";
        const long long now = time(nullptr);
        for (auto& e : a.events)
            if (e.end > now) row(0xe878, e.title, feeds::dayName(e.start, now) + (e.allDay ? "" : " " + feeds::hour(e.start)) + (e.place.empty() ? "" : " · " + e.place), ListRow::Plain);
        l.empty = !a.hasCalendar ? IS_PC ? "Choisis Configurer, puis colle le lien iCal de ton agenda à l'étape 4 de la page." : "Touche Configurer, puis colle le lien iCal de ton agenda à l'étape 4 de la page." : !err.empty() ? err : "Rien de prévu dans les 30 prochains jours.";
        break;
    }
    case ui::Notes:
        l.title = "Notes";
        l.button = "Ajouter";
        for (auto& n : v.notes) row(0xf1fc, n, "", ListRow::Trash);
        l.empty = IS_PC ? "Aucune note pour l'instant." : "Aucune note. Les deux premières s'affichent sur l'écran de repos.";
        break;
    case ui::Sounds:
        l.title = "Ambiance";
        l.button = v.music ? "Arrêter" : "";
        row(0xe425, "Arrêt automatique", sleepText, ListRow::Arrow);
        for (auto& x : AMBIENCE) row(x.icon, x.title, "", ListRow::Plain, false);
        break;
    case ui::Discover:
        l.title = "Découvrir";
        for (auto& i : IDEAS) row(i.icon, i.title, std::string("« ") + i.say + " »", ListRow::Plain);
        break;
    default: break;
    }
}

const char* alertName(const std::string& type) { return type == "TIMER" ? "Minuteur" : type == "ALARM" ? "Alarme" : "Rappel"; }

void applySound(const Prefs& p)
{
    s_mute = !p.speech;
    audio::setRing(p.ring);
    audio::setMode(IS_PC ? p.surround : p.output);
#ifdef PC_APP
    audio::setSpeakers(p.speakers);
#endif
}
void readClock(View& v)
{
    time_t t = time(nullptr);  // la 3DS donne déjà l'heure locale
    struct tm* m = gmtime(&t);
    char b[64];
    snprintf(b, sizeof(b), "%02d:%02d", m->tm_hour, m->tm_min);
    v.clock = b;
    v.date = lang::date(m->tm_wday, m->tm_mday, m->tm_mon);
}
} // namespace

int main()
{
    osSetSpeedupEnable(true);  // sans effet sur une ancienne 3DS
    gfxInitDefault();
    romfsInit();
    logx::init();
    LOG("ALXamz %s, build %s", IS_PC ? "PC" : "3DS", BUILD_STAMP);
    gfx::init();

    static u32* socBuf = (u32*)memalign(0x1000, 0x100000);
    Result soc = socBuf ? socInit(socBuf, 0x100000) : -1;
    Result ssl = sslcInit(0);
    bool netOk = net::init();
    bool micOk = mic::init();
    audio::init();
    player::init();
    images::start(2, IMAGE_CACHE, gfx::density());
    LOG("soc 0x%08lX, sslc 0x%08lX, curl %d, micro %d", (unsigned long)soc, (unsigned long)ssl, netOk, micOk);

    Prefs prefs;
    prefs.load();
    applyLanguage(prefs);
    loadCity();
    LightLock_Init(&s_lock);
    LightEvent_Init(&s_wake, RESET_ONESHOT);
    s_state.volume = prefs.volume;
    audio::setVolume(prefs.volume / 100.0f);
    applySound(prefs);
    s_state.profiles = Amazon::profiles();
    s_state.profilesVersion = 1;
    bool choosing = prefs.pick == 2 || (prefs.pick == 1 && s_state.profiles.size() > 1) || (IS_PC && s_state.profiles.empty());
    int first = s_state.profiles.empty() ? 1 : s_state.profiles[0].slot;
    for (auto& p : s_state.profiles)
        if (p.slot == prefs.account) first = p.slot;  // sans question : le dernier compte utilisé
    if (!choosing) push({Job::Switch, std::to_string(first), ""});
    else s_state.busy = false;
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
    bool keepAwake = false, wasLinking = false;
    (void)wasLinking;
    bool following = false;          // micro rouvert par une question d'Alexa
    bool dialog = false;
    int silences = 0;                // questions restées sans réponse, à la suite
    long long dialogAt = 0;
    std::string speech;
    static const std::vector<std::string> ANSWERS = {"Oui", "Non", "Je ne sais pas", "Probablement", "Probablement pas", "Répète", "Stop"};
    bool cutting = false;            // « Alexa » dit pendant une sonnerie ou une réponse
    std::string preferred, ringing;  // jeton de l'alarme en cours
    u64 ringUntil = 0;
    std::vector<std::string> rung;   // alarmes déjà arrêtées, en attente du thread réseau

    std::vector<Station> radios = loadRadios();
    const std::vector<Station> files = loadFiles();
    std::vector<LocalTimer> timers = loadTimers();
    std::vector<avs::Play> plays;    // attendent la fin de la voix
    std::vector<std::string> favorites = loadFavorites();
    const std::vector<std::string> photos = loadPhotos();
    size_t avatarAt = photos.empty() ? 0 : photos.size() - 1;
    size_t photo = photos.empty() ? 0 : (size_t)(platform::nowMs() / 1000) % photos.size();
    long long photoAt = platform::nowMs() + 20000;
    Recipe dishOpen;                 // recette affichée
    int recipeSeen = 0, step = 0;
    std::vector<std::string> notes = loadNotes();
    std::vector<LyricLine> lyrics;
    std::string lyricsKey, lyricsAsked;  // morceau des paroles affichées, et de la dernière recherche
    int lyricsSeen = 0;
    bool lyricsOn = false;
    static const int SLEEP[] = {0, 15, 30, 60, 90};  // arrêt automatique de la musique, en minutes
    int sleepIndex = 0;
    long long sleepAt = 0;
    std::string homeId;              // appareil ouvert en détail
    AccountData acc;                 // copie pour l'affichage
    int accSeen = 0, cleaning = 0;
    Skill skill;                     // skill ouverte (copie : la liste peut changer entre-temps)
    std::string qr, qrTitle;         // page d'une skill à ouvrir sur le téléphone
    auto account = [&](std::vector<std::string> args) {
        if (th) push({Job::Account, "", "", std::move(args)});
    };
    auto searchDish = [&](const std::string& dish) {
        account({"search", dish});
        Guard g;
        s_state.acc.loading[ui::Recipes] = true;
        s_state.acc.recipes.clear();
        s_state.accVersion++;
    };
    auto skillQr = [&](const std::string& name, const std::string& asin) {
        std::string page;
        {
            Guard g;
            page = s_state.amazonPage;
        }
        qrTitle = name;
        qr = "https://www." + page + (asin.empty() ? "/s?i=alexa-skills&k=" + urlEncode(name) : "/dp/" + asin);
    };
    int alertCount = timers.size();
    int radioOn = -1, fileOn = -1, nowSeen = 0, cardSeen = 0, pic[PIC_COUNT] = {0};
    std::vector<SavedProfile> profiles;
    int profilesSeen = 0, cursor = 0, profileNow = 0;
    Card card;
    NowPlaying now_;
    std::string songKey;             // morceau en cours ; change aussi quand la radio annonce un nouveau titre
    long long metaAt = 0, nowAt = 0;
    int lastMusic = 0, metaTries = 0;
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
        t.sub = IS_PC ? "Mon PC" : "Carte SD";
        t.origin = player::File;
        player::play(t);
        fileOn = i;
        radioOn = -1;
    };

#ifdef PC_APP
    remote::start();
#endif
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
        bool voiceKey, saysAlexa, timersDirty = false, metaJob = false;
        Job metaNext{Job::Meta, "", ""};
        std::string diag;
        int loadPage = -1;
        bool reload = false;
        std::string heard;
        {
            Guard g;
            v.status = s_state.status;
            v.link = s_state.link;
            v.linkCode = s_state.linkCode;
            v.busy = s_state.busy;
            v.linking = s_state.linking;
            v.linked = s_state.linked;
            voiceKey = s_state.voiceKey;
            saysAlexa = s_state.saysAlexa;
            alerts = s_state.alerts;
            out.swap(s_out);
            const player::Info pi = player::info();
            // Les radios locales sont annoncées aussi : « Alexa, stop » les arrête.
            s_state.pToken = pi.track.origin == player::Alexa ? pi.track.token : pi.state == player::Idle ? "" : "musique-locale";
            s_state.pOffset = pi.posMs;
            s_state.pState = pi.state == player::Idle ? "IDLE" : pi.state == player::Paused ? "PAUSED" : "PLAYING";
            v.music = pi.state;
            v.posMs = pi.posMs;
            v.canSkip = pi.track.origin == player::Alexa || pi.track.origin == player::File;
            if (s_state.stopMusic) {
                player::stop();
                plays.clear();
            }
            if (s_state.clearQueue) player::clearQueue();
            s_state.stopMusic = s_state.clearQueue = false;
            plays.insert(plays.end(), s_state.plays.begin(), s_state.plays.end());
            s_state.plays.clear();
            const std::string key = pi.state == player::Idle ? "" : jsonEscape(pi.track.url + pi.track.token + pi.live);
            if (key != songKey) {
                songKey = key;
                // Alexa donne parfois les infos juste avant le son : on ne les efface pas.
                if (pi.track.origin != player::Alexa || platform::nowMs() - nowAt > 20000) {
                    now_ = NowPlaying();
                    dropPics(6, 6);
                }
                metaTries = 0;
                metaAt = key.empty() ? 0 : platform::nowMs() + (pi.track.origin == player::Alexa ? 4000 : 300);
            }
            if (nowSeen != s_state.nowVersion) {
                nowSeen = s_state.nowVersion;
                if (s_state.nowKey.empty() || s_state.nowKey == songKey) {
                    if (s_state.now.title != now_.title) dropPics(6, 6);
                    now_ = s_state.now;
                    nowAt = platform::nowMs();
                }
            }
            if (s_state.metaAgainAt) {
                metaAt = s_state.metaAgainAt;
                s_state.metaAgainAt = 0;
            }
            if (cardSeen != s_state.cardVersion) {
                cardSeen = s_state.cardVersion;
                closeCard();
                card = s_state.card;
                cardUntil = platform::nowMs() + 45000;
                ui::cardShown();
            }
            if (profilesSeen != s_state.profilesVersion) {
                profilesSeen = s_state.profilesVersion;
                profiles = s_state.profiles;
                profileNow = s_state.profile;
                if (profileNow && prefs.account != profileNow) {
                    prefs.account = profileNow;
                    prefsDirty = true;
                }
                cursor = 0;
                for (size_t i = 0; i < profiles.size(); i++)
                    if (profiles[i].slot == profileNow) cursor = i;
                for (int i = 0; i < MAX_PROFILES; i++) {
                    images::Source a = picture(i < (int)profiles.size() ? profiles[i].photo : "", 68, 68, 34);
                    a.cover = true;
                    dropPics(AVATAR_PIC + i, AVATAR_PIC + i);
                    images::fetch(AVATAR_PIC + i, a);
                }
            }
            if (s_state.choose) choosing = true;
            reload = s_state.reload;
            s_state.reload = false;
            s_state.choose = false;
            // Du plus précis au plus général : infos trouvées, étiquette du fichier, titre annoncé, nom de la source.
            const bool radio = pi.track.origin == player::Radio;
            const bool noise = pi.track.origin == player::Ambience;
            std::string la, lt;
            if (now_.any) {
                v.song = now_.title;
                v.artist = now_.sub;
            } else if (!pi.tagTitle.empty()) {
                v.song = pi.tagTitle;
                v.artist = pi.tagArtist;
            } else if (music::splitTitle(pi.live, la, lt)) {
                v.song = lt;
                v.artist = la;
            } else {
                v.song = pi.track.title;
                v.artist = pi.track.sub;
            }
            if (radio && v.song != pi.track.title) v.artist += (v.artist.empty() ? "" : " · ") + pi.track.title;
            v.lenMs = radio ? 0 : pi.lenMs > 0 ? pi.lenMs : now_.lengthMs;
            v.canSeek = pi.seekable;
            v.pic[6] = pic[6];
            if (metaAt && platform::nowMs() >= metaAt && pi.state != player::Idle) {
                metaAt = 0;
                if (!noise && (radio || !now_.any || !pic[6])) {
                    Job m{Job::Meta, pi.track.url, std::to_string(pi.track.origin) + "\n"};
                    m.serial += (now_.any ? now_.title + "\n" + now_.sub : !pi.tagTitle.empty() ? pi.tagTitle + "\n" + pi.tagArtist : pi.live + "\n") + "\n" + songKey;
                    metaJob = true;
                    metaNext = m;
                    // Alexa publie parfois le titre en retard : deux autres essais.
                    if (pi.track.origin == player::Alexa && !now_.any && metaTries++ < 2) metaAt = platform::nowMs() + 9000;
                }
            }
            diag = s_state.diag;
            // Pages du compte : lues à l'ouverture, puis relues si elles ont plus d'une minute.
            const int page = ui::page();
            const bool remote = page == ui::House || page == ui::Lists || page == ui::Items || page == ui::Routines || page == ui::Skills || page == ui::News || page == ui::Calendar || (page == ui::Weather && !s_state.city.empty());
            const bool open = page == ui::News || page == ui::Calendar || page == ui::Weather;  // sans compte Amazon, et relues moins souvent
            auto due = [&](int p, long long every) { return !s_state.acc.loading[p] && (!s_state.acc.at[p] || platform::nowMs() - s_state.acc.at[p] > every); };
#ifdef PC_APP
            if (v.linked && page != ui::House && remote::watching() && due(ui::House, 60000)) loadPage = ui::House;
            else
#endif
            if (remote && (v.linked || open) && due(page, open ? 600000 : 60000)) loadPage = page;
            else if (s_state.acc.hasCalendar && !v.busy && due(ui::Calendar, 1800000)) loadPage = ui::Calendar;  // pour l'écran de repos
            else if (IS_PC && !s_state.city.empty() && due(ui::Weather, 1800000)) loadPage = ui::Weather;
            v.city = s_state.city;
            if (loadPage >= 0) {
                s_state.acc.loading[loadPage] = true;
                s_state.accVersion++;
            }
            if (lyricsSeen != s_state.lyricsVersion) {
                lyricsSeen = s_state.lyricsVersion;
                lyrics = s_state.lyrics;
                lyricsKey = s_state.lyricsKey;
                ui::cardShown();
            }
            if (s_state.openPage >= 0) {
                ui::setPage((ui::Page)s_state.openPage);
                s_state.openPage = -1;
            }
            if (recipeSeen != s_state.recipeVersion) {
                recipeSeen = s_state.recipeVersion;
                dishOpen = s_state.recipe;
                step = 0;
                dropPics(7, 7);
                closeCard();
                ui::cardShown();
                ui::setPage(ui::RecipePage);
            }
            if (accSeen != s_state.accVersion) {
                accSeen = s_state.accVersion;
                const bool freshNews = acc.news.empty() && !s_state.acc.news.empty();
                acc = s_state.acc;
                for (size_t i = 0; freshNews && i < 4 && i < acc.news.size(); i++) images::prefetch(picture(acc.news[i].image, 150, 180, 14));
            }
            if (!s_state.heard.empty()) heard.swap(s_state.heard);
            s_state.cards = prefs.cards;
            if (s_state.cancelTimers) timers.clear();
            for (size_t i = 0; i < s_state.newTimers.size() && timers.size() < 10; i++)
                timers.push_back({timerToken(), s_state.newTimers[i].first, s_state.newTimers[i].second, s_state.newIsAlarm[i], s_state.newLabels[i], true});
            timersDirty = s_state.cancelTimers || !s_state.newTimers.empty();
            s_state.cancelTimers = false;
            s_state.newTimers.clear();
            s_state.newIsAlarm.clear();
            s_state.newLabels.clear();
            if (!s_state.dropNotes.empty()) {
                for (auto& n : s_state.dropNotes) {
                    auto it = std::find(notes.begin(), notes.end(), n);
                    if (it != notes.end()) notes.erase(it);
                }
                saveNotes(notes);
                s_state.dropNotes.clear();
            }
            if (!s_state.newNotes.empty()) {
                for (auto& n : s_state.newNotes) notes.insert(notes.begin(), n);
                if (notes.size() > 50) notes.resize(50);
                saveNotes(notes);
                s_state.newNotes.clear();
            }
            if (s_state.notes != notes) s_state.notes = notes;
            s_state.notesOpen = ui::page() == ui::Notes;
            const bool asks = s_state.expect;
            if (s_state.expect) expect = true;
            s_state.expect = false;
            if (asks || !s_state.speech.empty()) dialogAt = platform::nowMs();
            if (platform::nowMs() - dialogAt > 120000 && !audio::playing()) s_state.dialog = false;  // conversation abandonnée
            dialog = s_state.dialog && s_state.linked;
            if (!s_state.speech.empty()) speech.swap(s_state.speech);
            s_state.speech.clear();
            if (prefs.volume != s_state.volume) {  // Alexa a changé le volume
                prefs.volume = s_state.volume;
                prefsDirty = true;
            }
            if (seen != s_state.version) {
                std::string keep = sel < (int)devices.size() ? devices[sel].serial : s_state.preferred;
                devices.clear();
                if (s_state.linked) {
                    Device here;
                    here.name = IS_PC ? "Ce PC" : "Cette 3DS";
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
        {
            int slot;
            Picture ready;
            for (int k = 0; k < (IS_PC ? 8 : 2) && images::poll(slot, ready); k++) {  // deux par image au plus, pour rester fluide
                if (slot >= PIC_COUNT) {
                    ui::picture(slot, ready);
                    continue;
                }
                gfx::freeImage(pic[slot]);
                pic[slot] = slot > 5 || card.kind != Card::None ? gfx::makeImage(ready) : 0;
            }
        }
        if (metaJob && th) push(metaNext);
        if (reload) {
            prefs.load();
            applyLanguage(prefs);
            quick = loadQuick();
            radios = loadRadios();
            favorites = loadFavorites();
            notes = loadNotes();
            audio::setVolume(prefs.volume / 100.0f);
            applySound(prefs);
            Guard g;
            s_state.volume = prefs.volume;
        }
        if (loadPage >= 0) account({"load", std::to_string(loadPage)});
        if (v.music && !lastMusic) {  // la musique démarre : on montre le lecteur
            ui::showPlayer();
            if (!IS_PC && radioOn < 0 && fileOn < 0) ui::setPage(ui::Music);
        }
        lastMusic = v.music;
        for (auto& b : out) ui::add(b.who, b.text);
        if (!heard.empty()) ui::heard(heard);
        if (!out.empty()) idle = 0;
        const std::string serial = sel < (int)devices.size() ? devices[sel].serial : "";
        const bool canTalk = v.linked && (serial == HERE || voiceKey);

        // --- Minuteurs et alarmes
        const long long now = platform::nowMs();
        bool found = false;
        if (timersDirty) saveTimers(timers);
        for (auto& t : timers) alerts.push_back({t.token, t.alarm ? "ALARM" : "TIMER", "", t.label, t.due, t.total});
        std::sort(alerts.begin(), alerts.end(), [](const avs::Alert& a, const avs::Alert& b) { return a.dueMs < b.dueMs; });
        std::vector<std::string> shown;  // jetons, dans l'ordre de v.alerts
        for (auto& a : alerts) {
            bool done = false;
            for (auto& r : rung) done = done || r == a.token;
            if (done) continue;
            v.alerts.push_back({a.label.empty() ? alertName(a.type) : a.label, a.dueMs - now, a.totalMs});
            shown.push_back(a.token);
            if (a.token == ringing) found = true;
            if (a.dueMs <= now && ringing.empty()) {
                ringing = a.token;
                ringUntil = now + 60000;
                found = true;
                LOG("alarme : sonne");
                if (!a.label.empty()) ui::add(Bubble::Alexa, "Rappel : " + a.label);
            }
        }
        if (!IS_PC && (int)shown.size() > alertCount) ui::setPage(ui::Timers);  // nouveau minuteur : on montre le compte à rebours
        alertCount = shown.size();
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
            float want = prefs.volume / 100.0f * (prefs.music / 100.0f) * (talk ? 0.15f : 1);
            if (sleepAt && sleepAt - now < 15000) want *= std::max(0LL, sleepAt - now) / 15000.0f;
            musicVol += (want - musicVol) * 0.2f;
            if (musicVol > want - 0.005f && musicVol < want + 0.005f) musicVol = want;
            audio::setMusicVolume(musicVol);
        }
        if (!IS_PC && card.kind != Card::None && now > cardUntil && !audio::speaking()) closeCard();
        if (audio::speaking()) cardUntil = std::max(cardUntil, now + 20000);
        if (!ringing.empty()) {
            backlight(true);
            idle = 0;
            if ((u64)now > ringUntil) stopRing();
            else if (!mic::recording()) audio::sound(audio::Alarm);
        }

        // Paroles : cherchées seulement si elles sont affichées, une fois par morceau.
        {
            std::string who = now_.any ? now_.sub.substr(0, now_.sub.find(" - ")) : v.artist.substr(0, v.artist.find(" · "));
            const std::string key = who + "\n" + v.song;
            if (lyricsOn && v.music >= player::Playing && key != lyricsAsked && !who.empty() && now_.provider != "noise" && th && songKey.compare(0, 6, "synth:") != 0) {
                lyricsAsked = key;
                lyrics.clear();
                account({"lyrics", key, who, v.song, std::to_string(v.lenMs)});
            }
            if (!v.music) lyricsOn = false;
            v.lyricsOn = lyricsOn;
            v.lyrics = &lyrics;
            v.lyricsBusy = lyricsOn && key == lyricsAsked && lyricsKey != lyricsAsked;
        }
        // Arrêt automatique, avec une baisse douce les 15 dernières secondes.
        if (sleepAt && now >= sleepAt) {
            player::stop();
            sleepAt = 0;
            sleepIndex = 0;
        }
        std::string sleepText = !sleepAt ? "Jamais" : "Dans " + std::to_string((sleepAt - now) / 60000 + 1) + " min";
        v.notes = notes;
        {
            const long long t = time(nullptr);
            for (auto& e : acc.events)
                if (e.end > t && e.start < t + 2 * 86400) {
                    v.nextEvent = feeds::dayName(e.start, t) + (e.allDay ? "" : " " + feeds::hour(e.start)) + " : " + e.title;
                    break;
                }
        }
        for (auto& h : acc.home)
            if (h.id == homeId) {
                v.home.name = h.name;
                v.home.info = h.info;
                v.home.power = h.power;
                v.home.on = h.on;
                v.home.dim = h.dim;
                v.home.color = h.color;
                v.home.white = h.white;
                v.home.thermo = h.thermo;
                v.home.bright = h.bright;
                v.home.target = h.target;
            }
        if (ui::page() == ui::Music) {  // jusqu'à 300 noms : seulement quand on les voit
            for (auto& r : radios) v.radios.push_back(r.name);
            for (auto& f : files) v.files.push_back(f.name);
        }
        v.pc = IS_PC;
        v.forecast = acc.forecast.city.empty() ? nullptr : &acc.forecast;
        if (ui::page() == ui::Music) v.found = acc.found;
        v.searching = acc.searching;
#ifdef PC_APP
        v.extra = pcapp::rows();
#endif
        v.choosing = choosing;
        v.cursor = cursor;
        for (size_t i = 0; i < profiles.size(); i++) {
            v.profiles.push_back({profiles[i].name, profiles[i].prime, pic[AVATAR_PIC + i]});
            if (profiles[i].slot == profileNow) {
                v.profile = profiles[i].name;
                v.prime = profiles[i].prime;
            }
        }
        v.playing = radioOn < (int)radios.size() ? radioOn : -1;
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
        v.dialog = dialog;
        v.quick = dialog ? ANSWERS : quick;
        v.sel = sel;
        v.build = std::string(BUILD_STAMP).substr(0, 10);
        for (auto& d : devices)
            v.devices.push_back({d.name, d.serial == HERE ? "Répond ici, avec la voix d'Alexa" : !d.online ? "Hors ligne" : d.speaker ? "En ligne" : "En ligne, sans garantie de réponse", d.online});
        v.recipe = dishOpen.title.empty() ? nullptr : &dishOpen;
        v.step = step;
        v.favorite = std::find(favorites.begin(), favorites.end(), dishOpen.page) != favorites.end();
        v.pic[7] = pic[7];
        // Cadre photo : une nouvelle image toutes les 30 s, seulement quand l'écran du haut est au repos.
        v.pic[8] = prefs.photos ? pic[8] : 0;
        if (prefs.photos && !photos.empty() && th && now >= photoAt && !s_dark && !v.music && !v.busy && !v.recording && !audio::playing() && card.kind == Card::None && ui::page() != ui::RecipePage) {
            photoAt = now + 30000;
            loadPicture(PHOTO_PIC, photos[photo++ % photos.size()], 400, 240, 0);
        }
        if (IS_PC && ui::page() == ui::Items) {  // les listes restent visibles à côté
            fillList(v, acc, ui::Lists, Skill(), false, favorites, sleepText);
            v.side = v.list;
            v.list = ListPage();
        }
        fillList(v, acc, IS_PC && ui::page() == ui::HomePage ? ui::House : ui::page(), skill, cleaning > 0, favorites, sleepText);
        if (cleaning > 0) cleaning--;
        v.qr = qr;
        v.qrTitle = qrTitle;
        v.qrHelp = qrTitle == "Amazon Prime" ? "Scanne le QR code du haut et connecte-toi avec ce compte Amazon pour voir ou gérer ton abonnement Prime." : qrTitle == "Marmiton" ? "Scanne le QR code du haut pour ouvrir la recherche sur ton téléphone." : "Scanne le QR code du haut et connecte-toi avec le même compte Amazon. Touche « Activer », puis suis les étapes si la skill demande un compte. Ferme ensuite cette page : la liste se mettra à jour.";
        readClock(v);
        if (v.recording) v.status = "Je t'écoute...";

        // --- Micro
        auto talk = [&](bool afterWake, int patience = 5) {
            following = false;
            if (!v.linked) ui::add(Bubble::Info, "Relie d'abord ton compte dans Réglages.");
            else if (!canTalk) ui::add(Bubble::Info, "Pour parler à cet appareil, il faut une clé vocale (Réglages, Compte). Avec le premier appareil de la liste, pas besoin.");
            else if (v.busy || v.recording) return false;
            else {
                stopRing();
                audio::stop();
                closeCard();
                if (ui::page() != ui::RecipePage) ui::setPage(ui::Home);  // en cuisine, on garde la recette ouverte
                if (mic::begin(afterWake, patience)) return true;
                ui::add(Bubble::Info, "Micro indisponible.");
            }
            return false;
        };
        mic::configure(prefs.wake && canTalk && micOk && !choosing, prefs.threshold());
        // La voix d'Alexa peut contenir « Alexa » : dans ce cas seulement, on n'écoute pas pendant qu'elle parle.
        mic::mute(v.busy || v.linking || (audio::speaking() && saysAlexa));
        switch (mic::poll()) {
        case Ear::Woke:
            LOG("mot magique%s", !ringing.empty() ? ", pendant une sonnerie" : audio::speaking() ? ", pendant une reponse" : "");
            backlight(true);
            idle = 0;
            cutting = !ringing.empty() || audio::speaking();
            if (cutting) expect = false;
            talk(true);  // coupe déjà la sonnerie ou la voix
            break;
        case Ear::Done:
            holding = false;
            {
                std::string say = mic::take();
                // « Alexa, stop » : la sonnerie ou la voix est déjà coupée. Une phrase aussi courte n'a pas besoin d'Amazon.
                if (cutting && !dialog && say.size() < 32000 * 23 / 10) {
                    cutting = false;
                    LOG("stop vocal");
                    break;
                }
                cutting = false;
                silences = 0;
                if (prefs.sounds) audio::sound(audio::Sent);
                push({Job::Voice, std::move(say), serial});
            }
            {
                Guard g;
                for (int p = 0; p < ui::PageCount; p++)
                if (p != ui::News && p != ui::Calendar && p != ui::Weather) s_state.acc.at[p] = 0;
            }
            break;
        case Ear::Silent:
            holding = false;
            if (following && dialog && th && silences++ == 0) push({Job::Event, "{}", "SpeechRecognizer.ExpectSpeechTimedOut"});  // Alexa répète sa question, ou s'arrête là
            else if (prefs.sounds && !cutting) audio::sound(audio::Error);
            following = false;
            cutting = false;
            break;
        case Ear::None: break;
        }
        if (!speech.empty() && !audio::playing()) {  // question lue jusqu'au bout
            for (auto k : {"SpeechSynthesizer.SpeechStarted", "SpeechSynthesizer.SpeechFinished"}) tell(k, "{\"token\":\"" + jsonEscape(speech) + "\"}");
            speech.clear();
        }
        if (expect && !v.busy && !audio::playing()) {  // Alexa a posé une question
            expect = false;
            if (prefs.follow && talk(false, 8)) following = true;
        }

        // --- Boutons et écran tactile
        touchPosition t = {};
        if (held & KEY_TOUCH) hidTouchRead(&t);
        ui::Action a = ui::touch(v, down & KEY_TOUCH, held & KEY_TOUCH, t.px, t.py);
        using A = ui::Action;
#ifdef PC_APP
        for (remote::Command c; a.kind == A::None && remote::next(c);) {  // ordres du téléphone, comme si on touchait l'écran
            static const std::vector<std::pair<const char*, A::Kind>> SIMPLE = {{"mic", A::MicDown}, {"stop", A::StopSound}, {"play", A::PlayPause}, {"next", A::Next}, {"prev", A::Previous}, {"timer", A::TimerStart}, {"untimer", A::TimerCancel}, {"vol", A::Volume}, {"radio", A::PlayRadio}, {"seek", A::Seek}, {"say", A::Say}};
            auto pick = [&](A::Kind k, int page, int arg) { a.kind = k; a.page = page; a.arg = arg; };
            for (auto& k : SIMPLE)
                if (c.kind == k.first) pick(k.second, -1, c.arg);
            if (a.kind == A::Volume) a.arg = std::max(0, std::min(100, c.arg));
            if ((a.kind == A::PlayRadio && (c.arg < 0 || c.arg >= (int)radios.size())) || (a.kind == A::TimerStart && (c.arg < 1 || c.arg > 86400)) || (a.kind == A::TimerCancel && c.arg < 0) || (a.kind == A::Seek && (c.arg < 0 || !v.canSeek))) a.kind = A::None;
            if (a.kind == A::Say && (a.text = trim(c.text).substr(0, 400)).empty()) a.kind = A::None;
            if (c.kind == "sound" && c.arg >= 0 && c.arg < (int)(sizeof(AMBIENCE) / sizeof(*AMBIENCE))) pick(A::Row, ui::Sounds, c.arg + 1);
            for (int i = 0; i < (int)acc.home.size(); i++) {
                const HomeDevice& h = acc.home[i];
                if (h.id != c.text || (!h.power && !h.scene)) continue;
                if (c.kind == "home") pick(A::Row, ui::House, i);
                else if (c.kind == "dim" && h.dim) {
                    pick(A::RowStep, ui::House, i * 2);
                    a.text = std::to_string(c.arg);
                }
            }
            std::string note = smart::tidyNote(c.text);
            for (char& x : note)
                if ((unsigned char)x < 32) x = ' ';
            if (c.kind == "note" && !note.empty() && notes.size() < 50) notes.insert(notes.begin(), note), saveNotes(notes);
            auto old = c.kind == "unnote" ? std::find(notes.begin(), notes.end(), c.text) : notes.end();
            if (old != notes.end()) notes.erase(old), saveNotes(notes);
        }
#endif
        if (v.linking) {
            if ((down & KEY_B) || a.kind == A::CloseLink) s_cancel = true;
        } else if (choosing) {
            const int n = profiles.size();
            if (down & (KEY_DLEFT | KEY_DUP | KEY_CPAD_LEFT)) cursor = (cursor + n) % (n + 1);
            if (down & (KEY_DRIGHT | KEY_DDOWN | KEY_CPAD_RIGHT)) cursor = (cursor + 1) % (n + 1);
            if (down & KEY_A) {
                a.kind = cursor < n ? A::ChooseProfile : A::AddProfile;
                a.arg = cursor;
            } else if ((down & KEY_B) && profileNow)
                choosing = false;
        } else if (!qr.empty()) {
            if ((down & KEY_B) || a.kind == A::CloseLink) {
                qr.clear();
                if (qrTitle == "Amazon Prime" && profileNow) account({"prime"});  // l'abonnement a peut-être changé
                Guard g;
                s_state.acc.at[ui::Skills] = s_state.acc.at[ui::House] = 0;  // à relire
            }
            a = ui::Action();
        } else {
            if (down & (KEY_L | KEY_R)) a.kind = A::MicDown;
            if (down & KEY_A) a.kind = A::Write;
            if (down & KEY_B) a.kind = A::StopSound;
            if (down & KEY_Y) a.kind = A::Refresh;
            if (down & KEY_SELECT) a.kind = A::Link;
            if (down & KEY_X) a.kind = A::PlayPause;
            if ((down & (KEY_CPAD_LEFT | KEY_CPAD_RIGHT)) && ui::page() == ui::RecipePage) a.kind = down & KEY_CPAD_LEFT ? A::StepPrev : A::StepNext;
            else if ((down & (KEY_CPAD_LEFT | KEY_CPAD_RIGHT)) && v.canSeek) {  // stick : 10 s en arrière ou en avant
                a.kind = A::Seek;
                a.arg = (int)std::max(0LL, v.posMs + (down & KEY_CPAD_LEFT ? -10000 : 10000));
            }
            if (!IS_PC && (down & KEY_DRIGHT)) ui::nextTab(1);
            if (!IS_PC && (down & KEY_DLEFT)) ui::nextTab(-1);
        }
        std::string cmd, launch;  // launch : identifiant de la skill à ouvrir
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
            else if (!(down & KEY_B) || !ui::back()) {
                if (v.music) player::stop();
            }
            if (a.arg == 1 || !v.music) plays.clear();
            expect = false;
            break;
        case A::PlayPause:
            if (v.music == player::Idle) {
                if (radios.empty()) break;
                a.kind = A::PlayRadio;
                a.arg = radioOn >= 0 && radioOn < (int)radios.size() ? radioOn : 0;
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
        case A::RadioSearch: {
            const std::string x = trim(askText("Nom ou style de radio", "Chercher", ""));
            if (x.empty()) break;
            account({"radios", x});
            Guard g;
            s_state.acc.searching = true;
            s_state.acc.found.clear();
            s_state.accVersion++;
            break;
        }
        case A::RadioTry:
        case A::RadioAdd:
            if (a.arg < (int)acc.found.size()) {
                const RadioHit& h = acc.found[a.arg];
                if (a.kind == A::RadioAdd) {
                    bool have = false;
                    for (auto& x : radios) have = have || x.url == h.url;
                    if (have || radios.size() >= 60) break;
                    radios.push_back({h.name, h.url});
                    saveRadios(radios);
                } else {
                    player::Track t;
                    t.url = h.url;
                    t.title = h.name;
                    t.sub = "Radio";
                    player::play(t);
                    radioOn = 1000;
                    fileOn = -1;
                }
            }
            break;
        case A::RadioDrop:
            if (a.arg < (int)radios.size()) {
                radios.erase(radios.begin() + a.arg);
                saveRadios(radios);
                if (radioOn < 1000) radioOn = radioOn == a.arg ? 1000 : radioOn > a.arg ? radioOn - 1 : radioOn;
            }
            break;
        case A::PlayPath: {  // fichiers déposés dans la fenêtre : le premier démarre, les autres suivent
            bool first = true;
            for (size_t p = 0; p < a.text.size();) {
                const size_t e = std::min(a.text.find('\n', p), a.text.size());
                player::Track t;
                t.url = a.text.substr(p, e - p);
                const size_t cut = t.url.find_last_of("/\\") + 1;
                t.title = t.url.substr(cut, t.url.rfind('.') - cut);
                t.sub = "Mon PC";
                t.origin = player::File;
                if (first) player::play(t);
                else player::enqueue(t);
                first = false;
                p = e + 1;
            }
            radioOn = 1000;
            fileOn = -1;
            break;
        }
        case A::Seek: player::seek(a.arg); break;
        case A::SwitchProfile:
            mic::cancel();
            choosing = !v.busy;
            break;
        case A::ChooseProfile:
        case A::AddProfile:
            if (!th || v.busy) break;
            choosing = false;
            if (a.kind == A::AddProfile) {
                s_cancel = false;
                push({Job::Add, "", ""});
            } else if (profiles[a.arg].slot != profileNow) {
                player::stop();
                audio::stop();
                closeCard();
                push({Job::Switch, std::to_string(profiles[a.arg].slot), ""});
            }
            ui::setPage(ui::Home);
            break;
        case A::PcSync:
            if (th && !v.busy) {
                std::string code = trim(askText("Code affiché sur la 3DS (bouton SELECT)", "Synchroniser", ""));
                if (code.empty()) break;
                choosing = false;
                ui::setPage(ui::Home);
                push({Job::Sync, code, ""});
            }
            break;
        case A::Extra:
#ifdef PC_APP
            pcapp::tap(a.arg);
#endif
            break;
        case A::ProfilePhoto:
            if (photos.empty() || !profileNow) {
                ui::add(Bubble::Info, IS_PC ? "Aucune photo dans ton dossier Images." : "Aucune photo. Prends-en une avec la console ou mets-la dans le dossier « photos ».");
                break;
            }
            // Chaque appui propose la photo suivante, montrée en haut.
            avatarAt = (avatarAt + 1) % photos.size();
            closeCard();
            card.kind = Card::Text;
            card.title = v.profile;
            card.sub = "Photo " + std::to_string(avatarAt + 1) + " sur " + std::to_string(photos.size());
            card.body = std::string(IS_PC ? "Clique" : "Touche") + " encore « Photo du compte » pour voir la suivante. La photo affichée est enregistrée.";
            cardUntil = now + 60000;
            loadPicture(CARD_PIC, photos[avatarAt], 150, 180, 14);
            account({"avatar", photos[avatarAt]});
            break;
        case A::ProfilePrime:
            qrTitle = "Amazon Prime";
            {
                Guard g;
                qr = "https://www." + s_state.amazonPage + (v.prime == 0 ? "/amazonprime" : "/mc");
            }
            break;
        case A::Diagnostic:
            closeCard();
            card.kind = Card::Text;
            card.title = "Diagnostic";
            card.sub = "Dernière demande à Alexa";
            card.body = lang::lines(diag + "\nImages : " + images::report());
            cardUntil = now + 120000;
            ui::cardShown();
            break;
        case A::Next:
        case A::Previous:
            if (fileOn >= 0) startFile((fileOn + (a.kind == A::Next ? 1 : files.size() - 1)) % files.size());
            else tell(a.kind == A::Next ? "PlaybackController.NextCommandIssued" : "PlaybackController.PreviousCommandIssued", "{}");
            break;
        case A::TimerStart:
            if (timers.size() < 10) {
                timers.push_back({timerToken(), now + a.arg * 1000LL, a.arg * 1000LL, 0, "", false});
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
        case A::AlarmSet:
        case A::ReminderSet: {
            if (timers.size() >= 10) break;
            std::string label;
            if (a.kind == A::ReminderSet && (label = trim(askText("De quoi veux-tu que je te rappelle ?", "Valider", ""))).empty()) break;
            time_t t = time(nullptr);
            struct tm* m = gmtime(&t);  // heure locale de la console
            long long left = ((a.arg * 60 - ((m->tm_hour * 60 + m->tm_min) * 60 + m->tm_sec) + 86399) % 86400 + 1) * 1000LL;
            timers.push_back({timerToken(), platform::nowMs() + left, left, 1, label, false});
            saveTimers(timers);
            if (prefs.sounds) audio::sound(audio::Sent);
            break;
        }
        case A::SideRow:
        case A::Row:
        case A::RowStep:
        case A::RowOpen:
        case A::RowLong: {
            const int page = a.page >= 0 ? a.page : a.kind == A::SideRow ? ui::Lists : ui::page() == ui::HomePage ? ui::House : ui::page(), i = a.kind == A::RowStep ? a.arg / 2 : a.arg;
            if (page == ui::House && i < (int)acc.home.size() && a.kind != A::RowLong) {
                HomeDevice& h = acc.home[i];
                if (a.kind == A::RowOpen || (h.thermo && !h.power)) {
                    homeId = h.id;
                    ui::setPage(ui::HomePage);
                    break;
                }
                if (h.scene && !h.power) {
                    account({"home", h.id, "sceneActivate"});
                    ui::add(Bubble::Info, "Scène « " + h.name + " » lancée.");
                    break;
                }
                if (!h.power) break;
                if (a.kind == A::RowStep) {
                    int now_ = h.bright < 0 ? 100 : h.bright;
                    h.bright = std::max(5, std::min(100, a.text.empty() ? now_ + (a.arg & 1 ? 20 : -20) : atoi(a.text.c_str())));
                    h.on = true;
                    account({"home", h.id, "setBrightness", std::to_string(h.bright)});
                } else {
                    h.on = !h.on;
                    account({"home", h.id, h.on ? "turnOn" : "turnOff"});
                }
                Guard g;  // affiché tout de suite, sans attendre Amazon
                s_state.acc.home = acc.home;
            } else if (page == ui::Lists && i < (int)acc.lists.size()) {
                Guard g;
                AccountData& d = s_state.acc;
                d.listId = acc.lists[i].id;
                d.listName = acc.lists[i].name;
                d.items.clear();
                d.at[ui::Items] = d.at[ui::Lists] = 0;
                s_state.accVersion++;
                ui::setPage(ui::Items);
            } else if (page == ui::Items && i == (int)acc.items.size()) {  // dernière ligne : tout ce qui est coché
                if (!cleaning) cleaning = 240;
                else {
                    cleaning = 0;
                    account({"clean"});
                    acc.items.erase(std::remove_if(acc.items.begin(), acc.items.end(), [](const ListItem& x) { return x.done; }), acc.items.end());
                }
            } else if (page == ui::Items && i < (int)acc.items.size()) {
                ListItem& it = acc.items[i];
                if (a.kind == A::RowLong) {
                    account({"delete", it.id});
                    acc.items.erase(acc.items.begin() + i);
                } else {
                    it.done = !it.done;
                    account({"check", it.id, it.done ? "1" : "0"});
                }
            } else if (page == ui::Routines && i < (int)acc.routines.size()) account({"routine", acc.routines[i].id});
            else if (page == ui::Skills) {
                if (i < (int)acc.skills.size()) {
                    skill = acc.skills[i];
                    ui::setPage(ui::SkillPage);
                } else if (i - (int)acc.skills.size() < (int)(sizeof(POPULAR) / sizeof(*POPULAR)))
{
                    skill = {"", POPULAR[i - acc.skills.size()], ""};
                    for (auto& x : acc.skills)
                        if (normalizeCommand(smart::skillName(x.name)) == normalizeCommand(skill.name)) skill = x;
                    ui::setPage(ui::SkillPage);
                }
            } else if (page == ui::News && i < (int)acc.news.size()) {
                closeCard();
                card.kind = Card::Text;
                card.title = acc.news[i].title;
                card.sub = "franceinfo";
                card.body = acc.news[i].body;
                cardUntil = now + 180000;
                ui::cardShown();
                loadPicture(CARD_PIC, acc.news[i].image, 150, 180, 14);
                for (int k = 1; k <= 2 && i + k < (int)acc.news.size(); k++) images::prefetch(picture(acc.news[i + k].image, 150, 180, 14));  // les suivantes seront instantanées
            } else if (page == ui::Calendar) {
                closeCard();
                int k = 0;
                const long long t = time(nullptr);
                for (auto& e : acc.events)
                    if (e.end > t && k++ == i) {
                        card.kind = Card::Text;
                        card.title = e.title;
                        card.sub = feeds::dayName(e.start, t) + (e.allDay ? "" : ", " + feeds::hour(e.start) + " - " + feeds::hour(e.end));
                        card.body = e.place;
                        cardUntil = now + 60000;
                        ui::cardShown();
                    }
            } else if (page == ui::Notes && i < (int)notes.size()) {
                if (a.kind == A::RowLong) notes.erase(notes.begin() + i);
                else {
                    std::string x = trim(askText("Modifier la note", "Enregistrer", notes[i]));
                    if (!x.empty()) notes[i] = x;
                }
                saveNotes(notes);
            } else if (page == ui::Sounds) {
                if (i == 0) {
                    sleepIndex = (sleepIndex + 1) % (int)(sizeof(SLEEP) / sizeof(*SLEEP));
                    sleepAt = SLEEP[sleepIndex] ? now + SLEEP[sleepIndex] * 60000LL : 0;
                } else if (i <= (int)(sizeof(AMBIENCE) / sizeof(*AMBIENCE))) {
                    player::Track t;
                    t.url = AMBIENCE[i - 1].url;
                    t.title = AMBIENCE[i - 1].title;
                    t.sub = "Son d'ambiance";
                    t.origin = player::Ambience;
                    player::play(t);
                    radioOn = 1000;  // déjà sur la bonne page : on n'ouvre pas le lecteur
                    fileOn = -1;
                }
            } else if (page == ui::Recipes) {
                const int n = acc.recipes.size(), fav = favorites.size(), ideas = n ? 0 : (int)(sizeof(DISHES) / sizeof(*DISHES));
                std::string open = i < n ? acc.recipes[i].page : i < n + fav ? favorites[i - n] : "";
                if (!open.empty()) {
                    account({"recipe", open});
                    Guard g;
                    s_state.acc.loading[ui::Recipes] = true;
                    s_state.accVersion++;
                } else if (i < n + fav + ideas) searchDish(DISHES[i - n - fav]);
                else {
                    qrTitle = "Marmiton";
                    qr = "https://www.marmiton.org/recettes/recherche.aspx?aqt=" + urlEncode(acc.dish.empty() ? "recette facile" : acc.dish);
                }
            } else if (page == ui::SkillPage && !skill.name.empty()) {
                const std::string name = smart::skillName(skill.name);
                if (i > 1 || (i == 1 && !skill.id.empty())) skillQr(skill.name, skill.asin);
                else if (th && !v.busy) {
                    cmd = i ? "active la skill " + name : "ouvre " + name;
                    if (!i) launch = skill.id;
                }
            } else if (page == ui::Discover && i < (int)(sizeof(IDEAS) / sizeof(*IDEAS)) && th && !v.busy && v.linked)
                cmd = IDEAS[i].say;
            break;
        }
        case A::Lyrics:
            lyricsOn = !lyricsOn;
            closeCard();
            ui::cardShown();
            break;
        case A::HomePower:
        case A::HomeDim:
        case A::HomeColor:
        case A::HomeWhite:
        case A::HomeTemp:
            for (auto& h : acc.home) {
                if (h.id != homeId) continue;
                if (a.kind == A::HomePower) {
                    h.on = !h.on;
                    account({"home", h.id, h.on ? "turnOn" : "turnOff"});
                } else if (a.kind == A::HomeDim) {
                    h.bright = std::max(5, std::min(100, a.text.empty() ? (h.bright < 0 ? 100 : h.bright) + (a.arg ? 10 : -10) : atoi(a.text.c_str())));
                    h.on = true;
                    account({"home", h.id, "setBrightness", std::to_string(h.bright)});
                } else if (a.kind == A::HomeTemp) {
                    const bool f = h.scale == "FAHRENHEIT";
                    h.target = std::max(f ? 41.0f : 5.0f, std::min(f ? 86.0f : 30.0f, (h.target > 0 ? h.target : f ? 68.0f : 20.0f) + a.arg * (f ? 1.0f : 0.5f)));
                    char b[16];
                    snprintf(b, sizeof(b), "%.1f", h.target);
                    account({"home", h.id, "setTargetTemperature", b});
                } else {
                    h.on = true;
                    account({"home", h.id, a.kind == A::HomeColor ? "setColor" : "setColorTemperature", a.kind == A::HomeColor ? ui::COLORS[a.arg].name : ui::WHITES[a.arg].name});
                }
                Guard g;
                s_state.acc.home = acc.home;
            }
            break;
        case A::StepNext:
        case A::StepPrev: {
            const int n = dishOpen.steps.size();
            if (a.kind == A::StepNext && step >= n) ui::back();
            else step = std::max(0, std::min(n, step + (a.kind == A::StepNext ? 1 : -1)));
            ui::cardShown();
            break;
        }
        case A::StepGo:
            step = std::max(0, std::min((int)dishOpen.steps.size(), a.arg));
            break;
        case A::CloseCard: closeCard(); break;
        case A::Say:
            if (!v.linked) ui::add(Bubble::Info, "Relie d'abord ton compte dans Réglages.");
            else if (th && !v.busy) {
                mic::cancel();
                cmd = a.text;
            }
            break;
        case A::StepRead:
            if (th && !v.busy) {
                std::string t = step ? dishOpen.steps[step - 1] : "Pour " + dishOpen.title + ", il te faut : ";
                if (!step)
                    for (auto& g : dishOpen.ingredients) t += g + ", ";
                account({"read", t});
            }
            break;
        case A::StepTimer: {
            const int at = a.arg ? a.arg : step;
            const int sec = at && at <= (int)dishOpen.steps.size() ? recipe::timerIn(dishOpen.steps[at - 1]) : 0;
            if (sec && timers.size() < 10) {
                timers.push_back({timerToken(), now + sec * 1000LL, sec * 1000LL, 0, "", false});
                saveTimers(timers);
                alertCount++;  // on reste sur la recette
                if (prefs.sounds) audio::sound(audio::Sent);
            }
            break;
        }
        case A::ToCart: {
            std::vector<std::string> args = {"cart"};
            for (auto& g : dishOpen.ingredients)
                if (!g.empty() && g.back() != ':') args.push_back(g);
            if (v.linked && args.size() > 1) {
                account(args);
                ui::add(Bubble::Info, "Ajout des ingrédients...");
            }
            break;
        }
        case A::Favorite: {
            auto it = std::find(favorites.begin(), favorites.end(), dishOpen.page);
            if (it != favorites.end()) favorites.erase(it);
            else favorites.insert(favorites.begin(), dishOpen.page);
            saveFavorites(favorites);
            break;
        }
        case A::ListButton:
            if (ui::page() == ui::Recipes) {
                std::string x = trim(askText("Quel plat veux-tu cuisiner ?", "Chercher", ""));
                if (!x.empty()) searchDish(x);
                break;
            }
            if (ui::page() == ui::News) {
                Guard g;
                s_state.acc.newsCat = a.arg ? a.arg - 1 : (s_state.acc.newsCat + 1) % feeds::NEWS_COUNT;
                s_state.acc.news.clear();
                s_state.acc.at[ui::News] = 0;
                s_state.acc.loading[ui::News] = false;
                s_state.accVersion++;
                break;
            }
            if (ui::page() == ui::Calendar) {
                if (!acc.hasCalendar && th && !v.busy) {
                    s_cancel = false;
                    push({Job::Link, "", ""});
                }
                Guard g;
                s_state.acc.at[ui::Calendar] = 0;
                break;
            }
            if (ui::page() == ui::Notes) {
                std::string x = trim(askText("Écris ta note", "Ajouter", ""));
                if (!x.empty()) {
                    notes.insert(notes.begin(), x);
                    saveNotes(notes);
                }
                break;
            }
            if (ui::page() == ui::Sounds) {
                player::stop();
                break;
            }
            if (ui::page() == ui::Weather) {
                std::string x = trim(askText("Quelle ville ?", "Valider", v.city));
                if (!x.empty()) saveCity(x);
                break;
            }
            if (!v.linked) break;
            if (ui::page() == ui::House) account({"discover"});
            else if (ui::page() == ui::Items) {
                std::string x = trim(askText("Que veux-tu ajouter ?", "Ajouter", ""));
                if (!x.empty()) account({"add", x});
            } else if (ui::page() == ui::Skills) {
                std::string x = trim(askText("Nom de la skill à chercher", "Chercher", ""));
                if (!x.empty()) {
                    skill = {"", x, ""};
                    ui::setPage(ui::SkillPage);
                }
            } else {
                Guard g;
                s_state.acc.at[ui::page()] = 0;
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
            else if (th && !v.busy) {  // répondre par écrit ferme le micro
                mic::cancel();
                cmd = a.kind == A::Quick ? v.quick[a.arg] : askText(dialog ? "Ta réponse" : "Que veux-tu dire à Alexa ?", "Envoyer", "");
            }
            break;
        case A::EditQuick: {
            if (dialog) break;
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
        case A::Sens: prefs.sens = a.arg ? a.arg - 1 : (prefs.sens + 1) % 3; break;
        case A::Follow: prefs.follow ^= 1; break;
        case A::Sounds: prefs.sounds ^= 1; break;
        case A::Theme: prefs.light ^= 1; break;
        case A::Language:
            prefs.lang = a.arg ? a.arg - 1 : (prefs.lang + 1) % 6;
            applyLanguage(prefs);
            break;
        // arg : valeur choisie + 1 ; 0 : la suivante
        case A::Glass: prefs.glass = a.arg ? a.arg - 1 : prefs.glass >= 100 ? 0 : prefs.glass >= 60 ? 100 : prefs.glass >= 30 ? 60 : 30; break;
        case A::Backdrop: prefs.backdrop = a.arg ? a.arg - 1 : (prefs.backdrop + 1) % 3; break;
        case A::VoiceFx: prefs.voice = a.arg ? a.arg - 1 : (prefs.voice + 1) % 3; break;
        case A::PickAccount: prefs.pick = a.arg ? a.arg - 1 : (prefs.pick + 1) % 3; break;
        case A::Accent: prefs.accent = a.arg ? a.arg - 1 : (prefs.accent + 1) % 5; break;
        case A::Dim: prefs.dim = (prefs.dim + 1) % 4; break;
        case A::SoundMode: {
            int& m = IS_PC ? prefs.surround : prefs.output;
            m = a.arg ? a.arg - 1 : (m + 1) % (IS_PC ? 4 : 3);
            break;
        }
        case A::Speakers: prefs.speakers = a.arg ? a.arg - 1 : !prefs.speakers; break;
        case A::Speech:
            prefs.speech ^= 1;
            if (!prefs.speech && audio::speaking()) audio::stop();
            break;
        case A::Ring: prefs.ring = a.arg ? a.arg - 1 : (prefs.ring + 1) % 4; break;
        case A::MusicVolume: prefs.music = a.arg ? std::max(10, std::min(100, a.arg)) : prefs.music > 75 ? 75 : prefs.music > 50 ? 50 : prefs.music > 25 ? 25 : 100; break;
        case A::BigText: prefs.big ^= 1; break;
        case A::Depth: prefs.depth ^= 1; break;
        case A::Cards: prefs.cards ^= 1; break;
        case A::Photos: prefs.photos ^= 1; break;
        case A::Volume: {
            prefs.volume = a.arg;
            Guard g;
            s_state.volume = a.arg;
            break;
        }
        default: changed = false;
        }
        if (a.kind == A::SoundMode || a.kind == A::Speakers || a.kind == A::Speech || a.kind == A::Ring) applySound(prefs);
        if (a.kind == A::Ring && ringing.empty() && !audio::speaking()) {  // aperçu
            audio::stop();
            audio::sound(audio::Alarm);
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
            if (ui::page() != ui::RecipePage) ui::setPage(ui::Home);
            ui::add(Bubble::Me, cmd);
            silences = 0;
            push({Job::Text, cmd, serial, {launch}});
            Guard g;
            for (int p = 0; p < ui::PageCount; p++)
                if (p != ui::News && p != ui::Calendar && p != ui::Weather) s_state.acc.at[p] = 0;  // une commande peut tout changer
        }
        // Appui court : arrêt automatique au silence. Appui maintenu : arrêt quand on relâche.
        if (holding && !(held & (KEY_L | KEY_R | KEY_TOUCH))) {
            if (osGetTime() - pressedAt > 450) mic::finish();
            holding = false;
        }
#ifdef PC_APP
        if (float w = window::takeWheel()) ui::wheel(v, w);
        if (!qr.empty()) {  // pas de QR code sur PC : la page s'ouvre dans le navigateur
            window::openUrl(qr);
            qr.clear();
            Guard g;
            s_state.acc.at[ui::Skills] = s_state.acc.at[ui::House] = 0;
        }
        if (v.linking && !wasLinking) window::openUrl("http://127.0.0.1:" + std::to_string(weblink::PORT));
        wasLinking = v.linking;
#endif
        if (held & (KEY_CPAD_UP | KEY_DUP)) ui::scrollTop(5);
        if (held & (KEY_CPAD_DOWN | KEY_DDOWN)) ui::scrollTop(-5);

        const bool awake = !v.alerts.empty() || v.music == player::Playing;
        if (awake != keepAwake) aptSetSleepAllowed(!(keepAwake = awake));  // capot fermé : le minuteur sonne quand même
        if (v.busy || v.recording || audio::playing()) idle = 0;
        static const int REST[] = {0, 45, 120, 300};
        if (prefs.dim && idle > 60 * REST[prefs.dim & 3] && !v.linking) backlight(false);
#ifdef PC_APP
        if (remote::due()) {
            remote::Extra x;
            x.cover = now_.image;
            for (auto& r : radios) x.radios.push_back(r.name);
            for (auto& n : AMBIENCE) x.sounds.push_back(n.title);
            x.home = &acc.home;
            x.homeBusy = acc.loading[ui::House];
            remote::publish(v, x);
        }
#endif
        ui::draw(v);
    }

    LOG("arret");
#ifdef PC_APP
    remote::stop();
#endif
    aptSetSleepAllowed(true);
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
    images::stop();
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
