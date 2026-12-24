#pragma once
// Résultat visuel envoyé par Alexa (interface TemplateRuntime), et image prête à afficher.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct Picture {
    int w = 0, h = 0, density = 1;  // taille en pixels réels, et pixels réels par pixel d'interface
    std::vector<uint32_t> px;  // R | G<<8 | B<<16 | A<<24
};
struct Card {
    enum Kind { None, Text, List, Weather } kind = None;
    std::string title, sub, body, image;
    std::vector<std::pair<std::string, std::string>> rows;  // liste : gauche, droite
    std::string now, high, low;                             // météo
    int icon = 0;                                           // icône de police, si pas d'image (0 : à deviner)
    struct Day { std::string name, high, low, image; int icon = 0; };
    std::vector<Day> days;
};
struct NowPlaying {  // informations du morceau (RenderPlayerInfo)
    std::string title, sub, provider, image;
    long long lengthMs = 0;
    bool any = false;
};
struct Forecast {  // page Météo
    struct Hour { std::string name; int temp = 0, icon = 0, rain = 0; };             // rain : risque de pluie, en %
    struct Day { std::string name; int high = 0, low = 0, icon = 0, rain = 0; };
    std::string city, country, label, sunrise, sunset;
    int now = 0, feels = 0, wind = 0, humidity = 0, icon = 0;
    std::vector<Hour> hours;
    std::vector<Day> days;
};
struct RadioHit { std::string name, sub, url, image; };  // radio trouvée sur Internet
