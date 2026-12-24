#pragma once
#include "card.h"
// Images en arrière-plan : plusieurs à la fois, sans bloquer Alexa ni l'interface, avec une mémoire des dernières vues.
namespace images {
struct Source {
    std::string url;       // adresse http(s) ou fichier de la carte SD
    std::string data;      // ou image déjà chargée (pochette d'un MP3)
    int w = 150, h = 150;  // taille maximale à l'écran
    int r = 0;             // rayon des coins
    bool cover = false;    // remplit tout le cadre en coupant les bords (photo de profil)
};
void start(int workers, size_t cacheBytes, int density);  // density : pixels réels par pixel d'interface (1 sur 3DS)
void stop();
// Demande l'image de l'emplacement `slot`. Une nouvelle demande annule la précédente ; adresse vide : annule seulement.
void fetch(int slot, const Source& s);
void prefetch(const Source& s);          // la garde prête, sans l'afficher
bool poll(int& slot, Picture& out);      // une image prête
std::string report();                    // pour le diagnostic : nombre d'images reçues et dernier échec
bool decode(const std::string& data, const Source& s, Picture& out);
}
