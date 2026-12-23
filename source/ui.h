#pragma once
#include "card.h"
#include "prefs.h"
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

struct View {  // tout ce qu'il faut pour dessiner une image
    Prefs prefs;
    std::string status, clock, date, link, build;
    bool linked = false, linking = false, busy = false, recording = false, speaking = false, ringing = false, confirmUnlink = false;
    float level = 0;
    std::vector<DeviceRow> devices;
    int sel = 0;
    std::vector<std::string> quick;
    std::vector<AlertRow> alerts;
    // Musique : 0 rien, 1 chargement, 2 lecture, 3 pause
    int music = 0, playing = -1;  // playing : ligne en cours dans la liste affichée (radios), -1 sinon
    bool canSkip = false;
    std::string song, artist;
    long long posMs = 0, lenMs = 0;
    std::vector<std::string> radios, files;
    int playingFile = -1;
    // Résultat affiché en haut, et images : 0 principale, 1 à 5 jours de météo, 6 pochette, 7 petite pochette
    const Card* card = nullptr;
    int pic[8] = {0};
    // Chronomètre
    long long chronoMs = 0;
    bool chronoOn = false;
};

namespace ui {
enum Page { Home, Music, Timers, SettingsPage, Devices };  // Devices : sous-page des réglages
struct Action {
    enum Kind {
        None, MicDown, Write, ToggleWake, Quick, EditQuick, Select, Refresh, CloseLink, Link, Unlink, StopSound,
        PlayPause, Next, Previous, PlayRadio, PlayFile, TimerStart, TimerCancel, ChronoToggle, ChronoReset,
        Sens, Follow, Volume, Sounds, Theme, Accent, Dim
    } kind = None;
    int arg = 0;  // rang dans une liste, valeur, ou durée en secondes
};
void add(Bubble::Who who, const std::string& text);
void setPage(Page p);
void nextTab(int dir);
void scrollTop(float dy);   // conversation ou résultat
void cardShown();           // nouveau résultat : retour en haut
Action touch(const View& v, bool down, bool held, int x, int y);
void draw(const View& v);
}
