#pragma once
// Résultat visuel envoyé par Alexa (interface TemplateRuntime), et image prête à afficher.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct Picture {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // R | G<<8 | B<<16 | A<<24
};
struct Card {
    enum Kind { None, Text, List, Weather } kind = None;
    std::string title, sub, body, image;
    std::vector<std::pair<std::string, std::string>> rows;  // liste : gauche, droite
    std::string now, high, low;                             // météo
    struct Day { std::string name, high, low, image; };
    std::vector<Day> days;
};
struct NowPlaying {  // informations du morceau (RenderPlayerInfo)
    std::string title, sub, provider, image;
    long long lengthMs = 0;
    bool any = false;
};
