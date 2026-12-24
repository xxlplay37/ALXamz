#pragma once
// Titre, artiste et pochette d'un morceau : étiquettes des fichiers, Radio France, Deezer. Testé sur PC.
#include "card.h"
#include <string>

namespace music {
struct Song {
    NowPlaying info;
    std::string cover;         // image contenue dans le fichier (JPEG ou PNG), sinon info.image
    long long againInMs = 0;   // radio : quand redemander, 0 : pas la peine
};
bool parseId3(const std::string& tag, Song& s);         // étiquette ID3v2.3 ou 2.4 entière ou coupée
bool fromFile(const std::string& path, Song& s);
bool splitTitle(const std::string& s, std::string& artist, std::string& title);  // « Artiste - Titre »
bool fromRadioFrance(const std::string& url, long long nowMs, Song& s);  // nowMs : heure UTC. false si ce n'est pas une de leurs radios
bool complete(NowPlaying& n);                           // cherche pochette et artiste manquants sur Deezer
}
