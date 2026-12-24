#include "sync.h"
#include "amazon.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include "util.h"
#include <cstdio>
#include <cstring>
#include <curl/curl.h>
#include <jansson.h>
#include <sys/stat.h>

namespace pairing {
constexpr int ROUNDS = 20000;  // ralentit quelqu'un qui essaierait tous les codes
static const char* const FILES[] = {"reglages.txt", "raccourcis.txt", "radios.txt", "recettes.txt", "notes.txt"};

std::string newCode()
{
    static const char A[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";  // sans I, O, 0 ni 1
    std::string r = randomBytes(8), c;
    for (size_t i = 0; i < r.size(); i++) {
        if (i == 4) c += '-';
        c += A[(unsigned char)r[i] & 31];
    }
    return c;
}
std::string cleanCode(const std::string& t)
{
    std::string o;
    for (char c : t) {
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) o += c;
    }
    return o;
}

std::string hmac(const std::string& key, const std::string& msg)
{
    std::string k = key.size() > 64 ? sha256(key) : key;
    k.resize(64, '\0');
    std::string in = k, out = k;
    for (int i = 0; i < 64; i++) {
        in[i] ^= 0x36;
        out[i] ^= 0x5C;
    }
    return sha256(out + sha256(in + msg));
}

std::string chacha20(const std::string& key, const std::string& nonce, const std::string& in)
{
    uint32_t s[16] = {0x61707865, 0x3320646e, 0x79622d32, 0x6b206574};
    auto word = [](const std::string& b, int i) { return (uint32_t)(uint8_t)b[i * 4] | (uint32_t)(uint8_t)b[i * 4 + 1] << 8 | (uint32_t)(uint8_t)b[i * 4 + 2] << 16 | (uint32_t)(uint8_t)b[i * 4 + 3] << 24; };
    for (int i = 0; i < 8; i++) s[4 + i] = word(key, i);
    s[12] = 1;
    for (int i = 0; i < 3; i++) s[13 + i] = word(nonce, i);
    std::string out = in;
    for (size_t p = 0; p < in.size(); p += 64, s[12]++) {
        uint32_t x[16];
        memcpy(x, s, sizeof(x));
        auto quarter = [&](int a, int b, int c, int d) {
            auto rot = [](uint32_t v, int n) { return v << n | v >> (32 - n); };
            x[a] += x[b]; x[d] = rot(x[d] ^ x[a], 16);
            x[c] += x[d]; x[b] = rot(x[b] ^ x[c], 12);
            x[a] += x[b]; x[d] = rot(x[d] ^ x[a], 8);
            x[c] += x[d]; x[b] = rot(x[b] ^ x[c], 7);
        };
        for (int i = 0; i < 10; i++) {
            quarter(0, 4, 8, 12); quarter(1, 5, 9, 13); quarter(2, 6, 10, 14); quarter(3, 7, 11, 15);
            quarter(0, 5, 10, 15); quarter(1, 6, 11, 12); quarter(2, 7, 8, 13); quarter(3, 4, 9, 14);
        }
        for (size_t i = 0; i < 64 && p + i < in.size(); i++) out[p + i] = in[p + i] ^ (char)((x[i / 4] + s[i / 4]) >> (8 * (i % 4)));
    }
    return out;
}

static std::string derive(const std::string& code, const std::string& salt)
{
    std::string k = sha256(salt + cleanCode(code));
    for (int i = 0; i < ROUNDS; i++) k = sha256(k + salt);
    return k;
}
static bool same(const std::string& a, const std::string& b)  // durée constante
{
    if (a.size() != b.size()) return false;
    unsigned char d = 0;
    for (size_t i = 0; i < a.size(); i++) d |= a[i] ^ b[i];
    return d == 0;
}
static std::string hex(const std::string& s) { return toHex((const unsigned char*)s.data(), s.size(), false); }
static std::string unhex(const std::string& h)
{
    std::string o;
    unsigned v;
    for (size_t i = 0; i + 1 < h.size() && sscanf(h.c_str() + i, "%2x", &v) == 1; i += 2) o += (char)v;
    return o;
}

// ---------------------------------------------------------------- Contenu : comptes et fichiers personnels
static std::string readFile(const std::string& p)
{
    std::string s;
    char b[2048];
    size_t n;
    if (FILE* f = fopen(p.c_str(), "rb")) {
        while ((n = fread(b, 1, sizeof(b), f)) > 0 && s.size() < 262144) s.append(b, n);
        fclose(f);
    }
    return s;
}
static bool writeFile(const std::string& p, const std::string& s)
{
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
    return fclose(f) == 0 && ok;
}

std::string pack()
{
    json_t *j = json_pack("{si s{} s{}}", "version", 1, "profiles", "files"), *p = json_object_get(j, "profiles"), *f = json_object_get(j, "files");
    for (auto& a : Amazon::profiles()) {
        json_t* x = json_loads(readFile(DATA_DIR "/comptes/" + std::to_string(a.slot) + ".json").c_str(), 0, nullptr);
        json_object_del(x, "photo");  // chemin d'une photo de la carte SD : sans intérêt ailleurs
        if (x) json_object_set_new(p, std::to_string(a.slot).c_str(), x);
    }
    for (auto n : FILES) {
        std::string s = readFile(std::string(DATA_DIR "/") + n);
        if (!s.empty()) json_object_set_new(f, n, json_stringn(s.data(), s.size()));
    }
    char* d = json_dumps(j, JSON_COMPACT);
    std::string o = d ? d : "";
    free(d);
    json_decref(j);
    return o;
}

bool unpack(const std::string& b, std::string& err)
{
    json_t *j = json_loadb(b.data(), b.size(), 0, nullptr), *p = json_object_get(j, "profiles"), *f = json_object_get(j, "files"), *v;
    const char* k;
    int n = 0;
    if (json_integer_value(json_object_get(j, "version")) != 1 || !json_object_size(p)) {
        err = json_is_object(p) ? "Aucun compte sur la 3DS. Relie d'abord ton compte Amazon là-bas." : "Réponse illisible. Mets les deux applications à jour.";
        json_decref(j);
        return false;
    }
    mkdir(DATA_DIR "/comptes", 0777);
    json_object_foreach(p, k, v)
    {
        const int slot = atoi(k);
        if (slot < 1 || slot > MAX_PROFILES || !json_is_object(v)) continue;
        char* d = json_dumps(v, JSON_COMPACT);
        if (d && writeFile(DATA_DIR "/comptes/" + std::to_string(slot) + ".json", d)) n++;
        free(d);
    }
    for (auto name : FILES)  // liste fermée : la 3DS ne choisit pas où l'on écrit
        if (const char* s = json_string_value(json_object_get(f, name))) writeFile(std::string(DATA_DIR "/") + name, s);
    json_decref(j);
    LOG("synchro: %d comptes recus", n);
    if (!n) err = "Impossible d'enregistrer les comptes.";
    return n > 0;
}

// ---------------------------------------------------------------- Côté 3DS
void Server::open()
{
    code = newCode();
    salt = randomBytes(16);
    key = derive(code, salt);
    failures = 0;
}
std::string Server::hello() const { return "{\"app\":\"ALXamz\",\"salt\":\"" + hex(salt) + "\"}"; }
bool Server::answer(const std::string& proof, std::string& body)
{
    if (failures >= 5 || code.empty()) return false;
    if (!same(unhex(trim(proof)), hmac(key, "demande"))) {
        failures++;
        LOG("synchro: mauvais code (%d)", failures);
        return false;
    }
    const std::string nonce = randomBytes(12), c = chacha20(key, nonce, pack());
    body = hex(nonce + c + hmac(key, "envoi" + nonce + c));
    LOG("synchro: comptes envoyes");
    return true;
}

// ---------------------------------------------------------------- Côté PC
static size_t append(char* p, size_t s, size_t n, void* u)
{
    ((std::string*)u)->append(p, s * n);
    return ((std::string*)u)->size() > 4096 ? 0 : s * n;
}

std::vector<std::string> find(const std::string& me)
{
    std::vector<std::string> out;
    size_t dot = me.rfind('.');
    if (dot == std::string::npos) return out;
    CURLM* m = curl_multi_init();
    struct Try { CURL* c; std::string host, body; };
    std::vector<Try> all(254);
    for (int i = 0; i < 254; i++) {  // les 254 adresses du réseau, toutes en même temps
        Try& t = all[i];
        t.host = me.substr(0, dot + 1) + std::to_string(i + 1);
        t.c = curl_easy_init();
        curl_easy_setopt(t.c, CURLOPT_URL, ("http://" + t.host + ":8080/sync").c_str());
        curl_easy_setopt(t.c, CURLOPT_CONNECTTIMEOUT_MS, 1500L);
        curl_easy_setopt(t.c, CURLOPT_TIMEOUT_MS, 4000L);
        curl_easy_setopt(t.c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(t.c, CURLOPT_WRITEFUNCTION, append);
        curl_easy_setopt(t.c, CURLOPT_WRITEDATA, &t.body);
        curl_multi_add_handle(m, t.c);
    }
    for (int run = 1; run;) {
        curl_multi_perform(m, &run);
        if (run) curl_multi_poll(m, nullptr, 0, 50, nullptr);
    }
    for (auto& t : all) {
        if (t.body.find("\"ALXamz\"") != std::string::npos) out.push_back(t.host);
        curl_multi_remove_handle(m, t.c);
        curl_easy_cleanup(t.c);
    }
    curl_multi_cleanup(m);
    LOG("synchro: %u console(s) trouvee(s)", (unsigned)out.size());
    return out;
}

bool pull(const std::string& host, const std::string& code, std::string& err)
{
    net::Request q;
    q.url = "http://" + host + ":8080/sync";
    q.media = true;
    q.secret = true;
    q.timeoutS = 15;
    net::Response r = net::send(q);
    size_t p = r.body.find("\"salt\":\"");
    if (!r.ok() || p == std::string::npos) {
        err = "La 3DS ne répond pas. Laisse l'écran du QR code ouvert.";
        return false;
    }
    const std::string key = derive(code, unhex(r.body.substr(p + 8, 32)));
    q.method = "POST";
    q.body = hex(hmac(key, "demande"));
    q.headers = {"Content-Type: text/plain"};
    r = net::send(q);
    if (r.status == 403) {
        err = "Code incorrect. Après 5 erreurs, ferme et rouvre l'écran du QR code.";
        return false;
    }
    const std::string b = unhex(trim(r.body));
    if (!r.ok() || b.size() < 44) {
        err = "La synchronisation a été interrompue.";
        return false;
    }
    const std::string nonce = b.substr(0, 12), c = b.substr(12, b.size() - 44);
    if (!same(b.substr(b.size() - 32), hmac(key, "envoi" + nonce + c))) {
        err = "Données abîmées pendant le transfert. Réessaie.";
        return false;
    }
    return unpack(chacha20(key, nonce, c), err);
}
} // namespace pairing
