#pragma once
// Télécommande : un téléphone du même Wi-Fi pilote la version PC. Le PC sert une petite page et exécute les ordres reçus.
// Coupé par défaut. Tout est chiffré et signé (ChaCha20 + HMAC-SHA256) avec une clé tirée au hasard, donnée par le QR code.
#include "amazon.h"
#include "ui.h"
#include <string>
#include <vector>

namespace remote {
constexpr int PORT = 8099;
struct Command {
    std::string kind, text;
    int arg = 0;
};
struct Extra {  // ce que View ne contient pas
    std::string cover;
    std::vector<std::string> radios, sounds;
    const std::vector<HomeDevice>* home = nullptr;
    bool homeBusy = false;
};
void start();                 // lit telecommande.txt et démarre si elle est activée
void stop();
bool on();
void enable(bool yes);
void newKey();                // les téléphones déjà reliés devront l'être de nouveau
std::string link();           // adresse du QR code, "" sans réseau
std::string address();        // « 192.168.1.20:8099 »
int addresses();              // nombre d'adresses du PC (Wi-Fi, câble, VPN...)
void otherAddress();
std::string pairCode();       // code à taper sur le téléphone, valable tant qu'on l'affiche
void openFirewall();          // demande à Windows (avec son accord) de laisser entrer les téléphones
std::string firewall();       // résultat, "" si rien n'a été demandé
std::string error();          // port occupé
bool watching();              // un téléphone est connecté en ce moment
bool next(Command& c);
bool due();                   // il est temps de publier l'état
void publish(const View& v, const Extra& x);
}
namespace ui {
void recent(std::vector<Bubble>& out, size_t max);  // derniers messages, du plus ancien au plus récent
}
