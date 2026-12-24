#pragma once
#include <string>
#include <utility>
#include <vector>

namespace net {
struct Response {
    long status = 0;          // 0 = pas de réponse (voir error)
    std::string body, error;
    std::vector<std::pair<std::string, std::string>> cookies;  // tous les Set-Cookie, redirections comprises
    long long serverTimeMs = 0;                                // en-tête Date
    bool ok() const { return status >= 200 && status < 300; }
};
struct Request {
    std::string method = "GET", url, body, cookie;
    std::vector<std::string> headers;
    int timeoutS = 25;
    bool media = false;  // image publique : http accepté, et toutes les autorités de certification
    bool secret = false;  // adresse privée (agenda) : seul le nom du site va dans le journal
};

bool init();
long long serverNow();  // heure UTC en ms d'après les réponses reçues, 0 si inconnue
void shutdown();
// client : connexions propres à un autre thread (images), nullptr pour le thread réseau.
void* newClient();
void freeClient(void* client);
Response send(const Request& r, void* client = nullptr);
// Envoi d'un fichier audio (formulaire multipart), pour la reconnaissance vocale.
Response sendAudio(const std::string& url, const std::string& bearer, const std::string& model, const std::string& wav);
} // namespace net
