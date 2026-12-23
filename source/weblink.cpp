#include "weblink.h"
#include "log.h"
#include "util.h"

#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace weblink {

static const char* HEAD =
    "<!doctype html><html lang=fr><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>Alexa sur 3DS</title><style>body{font:17px/1.5 system-ui,sans-serif;max-width:34em;margin:auto;padding:20px;"
    "background:#10151c;color:#e8edf2}a.b,button{display:inline-block;background:#28b5d8;color:#06222b;font:600 17px system-ui;"
    "padding:12px 18px;border:0;border-radius:10px;text-decoration:none}textarea,input{width:100%;box-sizing:border-box;"
    "font:15px monospace;padding:10px;border-radius:8px;border:1px solid #44525f;background:#1a222c;color:#fff;margin:8px 0}"
    "section{border-top:1px solid #2c3743;padding:8px 0 20px}.e{background:#5b2323;padding:10px;border-radius:8px}"
    ".o{background:#1d4a32;padding:10px;border-radius:8px}</style><h1>Alexa sur 3DS</h1>";

static std::string escape(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '&') o += "&amp;";
        else o += c;
    }
    return o;
}

static std::string page(const Amazon& az, const std::string& note, bool isError)
{
    std::string h = HEAD;
    if (!note.empty()) h += std::string("<p class=") + (isError ? "e>" : "o>") + escape(note) + "</p>";
    h += "<section><h2>1. Se connecter à Amazon</h2><p>";
    h += az.linked() ? "Un compte est déjà relié. Tu peux en relier un autre.</p>" : "La connexion se fait sur le site d'Amazon. La 3DS ne voit pas ton mot de passe.</p>";
    h += "<a class=b href=/amazon target=_blank rel=noreferrer>Ouvrir Amazon</a>"
         "<p>Si l'appli Amazon s'ouvre à la place, appuie longtemps sur le bouton et choisis « nouvel onglet ».</p></section>"
         "<section><h2>2. Coller l'adresse d'arrivée</h2><p>Après la connexion, une page blanche ou « introuvable » s'affiche : c'est normal. "
         "Copie toute son adresse (elle contient <b>maplanding</b>), puis colle-la ici.</p>"
         "<form method=post action=/lien><textarea name=url rows=4 required></textarea><button>Relier la 3DS</button></form></section>"
         "<section><h2>3. Voix (facultatif)</h2><p>Pour parler dans le micro, il faut une clé d'un service de reconnaissance vocale compatible OpenAI. "
         "Par défaut : Groq (console.groq.com). Tes enregistrements y sont envoyés. Sans clé, tu peux écrire tes commandes.</p>"
         "<form method=post action=/cle><input name=cle type=password autocomplete=off placeholder='";
    h += az.cfg.sttKey.empty() ? "Clé API" : "Clé déjà enregistrée";
    h += "'><button>Enregistrer la clé</button></form></section></html>";
    return h;
}

static void sendAll(int s, const std::string& d)
{
    size_t o = 0;
    while (o < d.size()) {
        int n = send(s, d.data() + o, d.size() - o, 0);
        if (n <= 0) return;
        o += n;
    }
}

static void reply(int s, const char* status, const std::string& extra, const std::string& body)
{
    sendAll(s, std::string("HTTP/1.1 ") + status + "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
               "Referrer-Policy: no-referrer\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n" + extra + "\r\n" + body);
}

static bool readable(int s, int ms)
{
    pollfd p = {s, POLLIN, 0};
    return poll(&p, 1, ms) > 0;
}

// Lit une requête entière (16 Ko max). false si le client abandonne.
static bool readRequest(int s, std::string& head, std::string& body)
{
    std::string d;
    size_t end = std::string::npos, need = 0;
    char buf[2048];
    while (d.size() < 16384) {
        if (!readable(s, 4000)) return false;
        int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        d.append(buf, n);
        if (end == std::string::npos) {
            end = d.find("\r\n\r\n");
            if (end == std::string::npos) continue;
            head = d.substr(0, end);
            std::string low = head;
            for (char& c : low)
                if (c >= 'A' && c <= 'Z') c += 32;
            size_t p = low.find("content-length:");
            if (p != std::string::npos) need = strtoul(low.c_str() + p + 15, nullptr, 10);
        }
        if (d.size() >= end + 4 + need) {
            body = d.substr(end + 4, need);
            return true;
        }
    }
    return false;
}

Result run(Amazon& az, const std::atomic<bool>& cancel, std::string& err)
{
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) {
        err = "Réseau indisponible.";
        return Result::Error;
    }
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(ls, (sockaddr*)&a, sizeof(a)) != 0 || listen(ls, 4) != 0) {
        LOG("weblink: bind/listen errno %d", errno);
        close(ls);
        err = "Impossible d'ouvrir la page de connexion.";
        return Result::Error;
    }
    LOG("weblink: en attente sur le port %d", PORT);
    Result res = Result::Cancelled;
    while (!cancel && res == Result::Cancelled) {
        if (!readable(ls, 200)) continue;
        int s = accept(ls, nullptr, nullptr);
        if (s < 0) continue;
        fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) & ~O_NONBLOCK);
        std::string head, body;
        if (readRequest(s, head, body)) {
            std::string first = head.substr(0, head.find("\r\n"));
            LOG("weblink: %.40s", first.c_str());
            if (first.compare(0, 12, "GET /amazon ") == 0) {
                std::string u = az.loginUrl();
                if (u.empty()) reply(s, "500 Erreur", "", page(az, "Générateur aléatoire indisponible.", true));
                else reply(s, "302 Found", "Location: " + u + "\r\n", "");
            } else if (first.compare(0, 11, "POST /lien ") == 0) {
                std::string e;
                if (az.finishLogin(urlDecode(queryParam(body, "url")), e)) {
                    reply(s, "200 OK", "", std::string(HEAD) + "<p class=o>C'est fait ! Tu peux fermer cette page et reprendre la 3DS.</p></html>");
                    res = Result::Linked;
                } else
                    reply(s, "200 OK", "", page(az, e, true));
            } else if (first.compare(0, 10, "POST /cle ") == 0) {
                std::string k = trim(urlDecode(queryParam(body, "cle")));
                bool bad = k.empty() || k.find_first_of("\r\n \"") != std::string::npos;
                if (!bad) {
                    az.cfg.sttKey = k;
                    bad = !az.save();
                }
                reply(s, "200 OK", "", page(az, bad ? "Clé non enregistrée." : "Clé enregistrée. Le micro est prêt.", bad));
            } else if (first.compare(0, 6, "GET / ") == 0)
                reply(s, "200 OK", "", page(az, "", false));
            else
                reply(s, "404 Introuvable", "", "");
        }
        shutdown(s, SHUT_WR);
        if (readable(s, 500)) {  // laisse le temps au téléphone de tout recevoir
            char t[256];
            recv(s, t, sizeof(t), 0);
        }
        close(s);
    }
    close(ls);
    return res;
}
} // namespace weblink
