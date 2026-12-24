#include "weblink.h"
#include "lang.h"
#include "log.h"
#include "sync.h"
#include "util.h"

#include <cerrno>
#ifdef _WIN32
#include "compat_net.h"
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace weblink {

static const char* HEAD =
    "<!doctype html><html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>ALXamz</title><style>body{font:17px/1.5 system-ui,sans-serif;max-width:34em;margin:auto;padding:20px;"
    "background:#10151c;color:#e8edf2}a.b,button{display:inline-block;background:#28b5d8;color:#06222b;font:600 17px system-ui;"
    "padding:12px 18px;border:0;border-radius:10px;text-decoration:none}textarea,input{width:100%;box-sizing:border-box;"
    "font:15px monospace;padding:10px;border-radius:8px;border:1px solid #44525f;background:#1a222c;color:#fff;margin:8px 0}"
    "section{border-top:1px solid #2c3743;padding:8px 0 20px}.e{background:#5b2323;padding:10px;border-radius:8px}"
    ".o{background:#1d4a32;padding:10px;border-radius:8px}</style><h1>ALXamz</h1>";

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
    if (!note.empty()) h += std::string("<p class=") + (isError ? "e>" : "o>") + escape(lang::tr(note)) + "</p>";
    auto T = [](const char* s) { return lang::tr(s); };
    h += "<section><h2>" + T("1. Se connecter à Amazon") + "</h2><p>";
    h += T(az.linked() ? "Un compte est déjà relié. Tu peux en relier un autre." : "La connexion se fait sur le site d'Amazon. La 3DS ne voit pas ton mot de passe.") + "</p>";
    h += "<a class=b href=/amazon target=_blank rel=noreferrer>" + T("Ouvrir Amazon") + "</a><p>" + T("Si l'appli Amazon s'ouvre à la place, appuie longtemps sur le bouton et choisis « nouvel onglet ».") + "</p></section>";
    h += "<section><h2>" + T("2. Coller l'adresse d'arrivée") + "</h2><p>" + T("Après la connexion, une page blanche ou « introuvable » s'affiche : c'est normal. Copie toute son adresse (elle contient <b>maplanding</b>), puis colle-la ici.") +
         "</p><form method=post action=/lien><textarea name=url rows=4 required></textarea><button>" + T("Relier la 3DS") + "</button></form></section>";
    h += "<section><h2>" + T("3. Voix (facultatif)") + "</h2><p>" + T("Pour parler dans le micro, il faut une clé d'un service de reconnaissance vocale compatible OpenAI. Par défaut : Groq (console.groq.com). Tes enregistrements y sont envoyés. Sans clé, tu peux écrire tes commandes.") +
         "</p><form method=post action=/cle><input name=cle type=password autocomplete=off placeholder=\"" + T(az.cfg.sttKey.empty() ? "Clé API" : "Clé déjà enregistrée") + "\"><button>" + T("Enregistrer la clé") + "</button></form></section>";
    h += "<section><h2>" + T("4. Calendrier (facultatif)") + "</h2><p>" + T("Colle le lien iCal de ton agenda. Google Agenda : Paramètres, ton agenda, « Adresse secrète au format iCal ». Ce lien donne accès à ton agenda : il reste sur ta carte SD.") +
         "</p><form method=post action=/agenda><input name=url type=url autocomplete=off placeholder=\"" + (az.cfg.ical.empty() ? std::string("https://...") : T("Lien déjà enregistré")) + "\"><button>" + T("Enregistrer le lien") + "</button></form></section>";
    h += "<section><h2>" + T("Un problème ?") + "</h2><p><a class=b href=/journal>" + T("Voir le journal") + "</a></p><p>" + T("Il ne contient ni jeton ni clé. Copie-le pour demander de l'aide.") + "</p></section></html>";
    return h;
}

#ifndef _WIN32
static void blocking(int s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) & ~O_NONBLOCK); }
#endif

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
    pollfd p = {};
    p.fd = s;
    p.events = POLLIN;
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

Result run(Amazon& az, const std::atomic<bool>& cancel, std::string& err, void (*onCode)(const std::string&))
{
    pairing::Server pc;
    if (onCode) {
        pc.open();
        onCode(pc.code);
    }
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
        blocking(s);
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
                    reply(s, "200 OK", "", std::string(HEAD) + "<p class=o>" + lang::tr("C'est fait ! Tu peux fermer cette page et reprendre la 3DS.") + "</p></html>");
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
            } else if (first.compare(0, 13, "POST /agenda ") == 0) {
                std::string u = trim(urlDecode(queryParam(body, "url")));
                bool bad = (u.compare(0, 8, "https://") != 0 && u.compare(0, 9, "webcal://") != 0) || u.find_first_of("\r\n \"") != std::string::npos;
                if (!bad) {
                    az.cfg.ical = u;
                    bad = !az.save();
                }
                reply(s, "200 OK", "", page(az, bad ? "Lien non enregistré : il doit commencer par https:// ou webcal://" : "Calendrier enregistré.", bad));
            } else if (onCode && first.compare(0, 10, "GET /sync ") == 0)
                reply(s, "200 OK", "", pc.hello());
            else if (onCode && first.compare(0, 11, "POST /sync ") == 0) {
                std::string out;
                if (pc.answer(body, out)) {
                    reply(s, "200 OK", "", out);
                    res = Result::Synced;
                } else
                    reply(s, "403 Refus", "", "");
            } else if (first.compare(0, 13, "GET /journal ") == 0)
                reply(s, "200 OK", "", std::string(HEAD) + "<p><a href=/>" + lang::tr("Retour") + "</a></p><pre style='white-space:pre-wrap;font-size:12px;user-select:all'>" + escape(logx::recent()) + "</pre></html>");
            else if (first.compare(0, 6, "GET / ") == 0)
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
