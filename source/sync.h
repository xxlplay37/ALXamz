#pragma once
// Synchronisation 3DS -> PC sur le Wi-Fi local. La 3DS affiche un code ; tout ce qui circule est chiffré avec une clé
// tirée de ce code (ChaCha20 + HMAC-SHA256). Sans le code, ni la lecture ni la modification ne sont possibles.
#include <string>
#include <vector>

namespace pairing {
std::string newCode();                             // « K7QF-3MPA » : 8 caractères sans ambiguïté
std::string cleanCode(const std::string& typed);   // majuscules, sans tiret ni espace

struct Server {  // un par page de liaison ouverte
    std::string code, salt, key;
    int failures = 0;
    void open();
    std::string hello() const;                                   // réponse à GET /sync
    bool answer(const std::string& proof, std::string& body);    // POST /sync ; false : mauvais code
};
std::vector<std::string> find(const std::string& myIp);          // adresses des 3DS qui attendent sur le réseau
bool pull(const std::string& host, const std::string& code, std::string& err);  // reçoit et enregistre tout

// Exposés pour les tests
std::string hmac(const std::string& key, const std::string& msg);
std::string chacha20(const std::string& key, const std::string& nonce, const std::string& in);
std::string pack();
bool unpack(const std::string& bundle, std::string& err);
}
