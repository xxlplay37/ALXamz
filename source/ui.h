#pragma once
#include "card.h"
#include "feeds.h"
#include "prefs.h"
#include "recipe.h"
#include <string>
#include <vector>

struct Bubble {
    enum Who { Me, Alexa, Info } who;
    std::string text;
};
struct DeviceRow {
    std::string name, sub;
    bool online = false;
};
struct AlertRow {
    std::string label;
    long long leftMs = 0, totalMs = 0;
};

// Page faite d'une liste : maison, listes, routines, skills... Le contenu est fourni par main.cpp.
struct ListRow {
    enum Look { Plain, Toggle, Check, Arrow, Trash } look = Plain;
    int icon = 0;  // code de l'icône
    std::string title, sub;
    std::string image;  // adresse d'une vignette (version PC)
    bool on = false, faded = false;
    bool more = false;  // toucher la ligne ouvre une page de réglages
    int value = -1;  // intensité de 0 à 100, avec boutons - et + ; -1 : pas de réglage
};
struct ListPage {
    std::string title, button, empty;  // button : en haut à droite, "" si aucun
    std::vector<ListRow> rows;
    bool loading = false;
};

struct ProfileRow {
    std::string name;
    int prime = -1, pic = 0;  // pic : photo, 0 : initiale
};
struct HomeView {  // appareil de la maison ouvert en détail
    std::string name, info;
    bool power = false, on = false, dim = false, color = false, white = false, thermo = false;
    int bright = -1;
    float target = 0;
};

struct View {  // tout ce qu'il faut pour dessiner une image
    Prefs prefs;
    std::string status, clock, date, link, build, linkCode;  // linkCode : code à taper sur le PC
    bool pc = false;                    // version PC
    std::vector<std::pair<std::string, std::string>> extra;  // réglages propres au PC : nom, valeur
    bool linked = false, linking = false, busy = false, recording = false, speaking = false, ringing = false, confirmUnlink = false;
    bool dialog = false;                // Alexa (ou une skill) attend une réponse : les raccourcis proposent des réponses
    float level = 0;
    std::vector<DeviceRow> devices;
    int sel = 0;
    std::vector<std::string> quick;
    std::vector<AlertRow> alerts;
    // Musique : 0 rien, 1 chargement, 2 lecture, 3 pause
    int music = 0, playing = -1;  // playing : ligne en cours dans la liste affichée (radios), -1 sinon
    bool canSkip = false, canSeek = false;
    std::string song, artist;
    long long posMs = 0, lenMs = 0;
    std::vector<std::string> radios, files;
    int playingFile = -1;
    // Résultat affiché en haut, et images : 0 principale, 1 à 5 jours de météo, 6 pochette, 7 recette, 8 cadre photo
    const Card* card = nullptr;
    int pic[9] = {0};
    bool choosing = false;              // écran de choix du compte
    int cursor = 0;
    std::vector<ProfileRow> profiles;
    std::string profile;                // compte utilisé
    int prime = -1;
    const Recipe* recipe = nullptr;     // recette ouverte
    int step = 0;                       // 0 : ingrédients, puis les étapes
    bool favorite = false;
    ListPage side;                      // version PC : les listes, à côté de leurs éléments
    ListPage list;                      // contenu de la page affichée, si c'est une liste
    std::string qr, qrTitle, qrHelp;    // QR code à montrer en grand (page d'une skill), "" sinon
    HomeView home;
    const std::vector<LyricLine>* lyrics = nullptr;
    bool lyricsOn = false, lyricsBusy = false;
    std::vector<std::string> notes;     // écran de repos
    std::string nextEvent;
    const Forecast* forecast = nullptr;  // version PC : page Météo
    std::string city;
    std::vector<RadioHit> found;         // version PC : radios trouvées
    bool searching = false;
    // Chronomètre
    long long chronoMs = 0;
    bool chronoOn = false;
};

namespace ui {
enum Page { Home, Music, House, Timers, More, SettingsPage, Devices, Lists, Items, Routines, Skills, SkillPage, Discover, Recipes, News, Calendar, Notes, Sounds, RecipePage, HomePage, Weather, PageCount };  // 5 onglets, puis les sous-pages
struct Action {
    enum Kind {
        None, MicDown, Write, ToggleWake, Quick, EditQuick, Select, Refresh, CloseLink, Link, Unlink, StopSound,
        PlayPause, Next, Previous, Seek, PlayRadio, PlayFile, TimerStart, TimerCancel, ChronoToggle, ChronoReset, AlarmSet, ReminderSet, Row, RowStep, RowLong, RowOpen, ListButton, HomePower, HomeDim, HomeColor, HomeWhite, HomeTemp, Lyrics, StepNext, StepPrev, StepRead, StepTimer, ToCart, Favorite,
        Sens, Follow, Volume, Sounds, Theme, Accent, Dim, Cards, Photos, Diagnostic, ChooseProfile, AddProfile, SwitchProfile, ProfilePhoto, ProfilePrime, PcSync, Extra, PickAccount, Language, Glass, Backdrop, VoiceFx, SoundMode, Speakers, Speech, Ring, MusicVolume, BigText, Depth,
        Say, RadioSearch, RadioTry, RadioAdd, RadioDrop, PlayPath, CloseCard, StepGo, SideRow  // version PC : phrase tapée, fermer la fiche, aller à une étape, choisir une liste
    } kind = None;
    int arg = 0;  // rang dans une liste, valeur, ou durée en secondes
    int page = -1;          // télécommande : la ligne est sur cette page, même si une autre est affichée
    std::string text = {};  // version PC : phrase tapée (Say), intensité choisie (RowStep, HomeDim)
};
// Couleurs proposées pour les lampes : nom attendu par Amazon et couleur affichée.
extern const struct Swatch { const char* name; unsigned rgb; } COLORS[8], WHITES[5];
void add(Bubble::Who who, const std::string& text);
void heard(const std::string& text);  // remplace le dernier « (message vocal) » par la phrase comprise
void setPage(Page p);
void showPlayer();          // onglet Lecture de la page Musique
Page page();
bool back();                // revient à la page précédente ; false si on est sur un onglet
void nextTab(int dir);
void scrollTop(float dy);   // conversation ou résultat
void cardShown();           // nouveau résultat : retour en haut
void wheel(const View& v, float dy);  // molette de la souris, sur la page du bas
Action touch(const View& v, bool down, bool held, int x, int y);
void languageChanged();
void picture(int slot, const Picture& p);  // version PC : vignette demandée par l'interface
void draw(const View& v);
}
