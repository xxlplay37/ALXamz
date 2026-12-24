#include "music.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include "util.h"
#include <algorithm>
#include <cstring>
#include <ctime>
#include <jansson.h>

namespace music {
static void utf8(std::string& o, unsigned c)
{
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) {
        o += (char)(0xC0 | c >> 6);
        o += (char)(0x80 | (c & 63));
    } else if (c < 0x10000) {
        o += (char)(0xE0 | c >> 12);
        o += (char)(0x80 | (c >> 6 & 63));
        o += (char)(0x80 | (c & 63));
    } else {
        o += (char)(0xF0 | c >> 18);
        o += (char)(0x80 | (c >> 12 & 63));
        o += (char)(0x80 | (c >> 6 & 63));
        o += (char)(0x80 | (c & 63));
    }
}

static std::string text(const std::string& d)
{
    if (d.empty()) return "";
    std::string o;
    int enc = d[0];
    if (enc == 3) o = d.substr(1);
    else if (enc == 0)
        for (size_t i = 1; i < d.size() && d[i]; i++) utf8(o, (unsigned char)d[i]);
    else {
        size_t i = 1;
        bool be = enc == 2;
        if (d.size() >= 3 && ((unsigned char)d[1] == 0xFF || (unsigned char)d[1] == 0xFE)) {
            be = (unsigned char)d[1] == 0xFE;
            i = 3;
        }
        for (; i + 1 < d.size(); i += 2) {
            unsigned a = (unsigned char)d[i], b = (unsigned char)d[i + 1], c = be ? a << 8 | b : b << 8 | a;
            if (!c) break;
            if (c >= 0xD800 && c < 0xDC00 && i + 3 < d.size()) {
                unsigned a2 = (unsigned char)d[i + 2], b2 = (unsigned char)d[i + 3], l = be ? a2 << 8 | b2 : b2 << 8 | a2;
                c = 0x10000 + ((c - 0xD800) << 10) + (l - 0xDC00);
                i += 2;
            }
            utf8(o, c);
        }
    }
    return trim(o.substr(0, o.find('\0')));
}

bool parseId3(const std::string& t, Song& s)
{
    if (t.size() < 20 || t.compare(0, 3, "ID3") != 0 || (t[3] != 3 && t[3] != 4)) return false;
    const unsigned char* b = (const unsigned char*)t.data();
    const bool v4 = b[3] == 4;
    auto size = [&](size_t p, bool sync) { return sync ? (size_t)(b[p] << 21 | b[p + 1] << 14 | b[p + 2] << 7 | b[p + 3]) : (size_t)((unsigned)b[p] << 24 | b[p + 1] << 16 | b[p + 2] << 8 | b[p + 3]); };
    size_t p = 10;
    if (b[5] & 0x40) p += v4 ? size(10, true) : 4 + size(10, false);
    std::string album;
    while (p + 10 <= t.size() && b[p]) {
        std::string id = t.substr(p, 4);
        size_t n = size(p + 4, v4);
        p += 10;
        if (!n || p + n > t.size()) break;
        if (id == "TIT2") s.info.title = text(t.substr(p, n));
        else if (id == "TPE1") s.info.sub = text(t.substr(p, n));
        else if (id == "TALB") album = text(t.substr(p, n));
        else if (id == "TLEN") s.info.lengthMs = atoll(text(t.substr(p, n)).c_str());
        else if (id == "APIC" && s.cover.empty()) {
            // encodage, type MIME, genre d'image, description, image : on va droit au début du JPEG ou du PNG
            std::string d = t.substr(p, n);
            size_t j = d.find("\xFF\xD8\xFF"), g = d.find("\x89PNG");
            size_t at = std::min(j, g);
            if (at < 400) s.cover = d.substr(at);
        }
        p += n;
    }
    if (!album.empty()) s.info.sub += (s.info.sub.empty() ? "" : " - ") + album;
    s.info.any = !s.info.title.empty();
    return s.info.any || !s.cover.empty();
}

bool splitTitle(const std::string& in, std::string& artist, std::string& title)
{
    size_t p = in.find(" - ");
    if (p == std::string::npos) return false;
    artist = trim(in.substr(0, p));
    title = trim(in.substr(p + 3));
    if (artist.size() > 2 && artist.find_first_not_of("0123456789. ") == std::string::npos) return false;  // « 01 - Titre »
    // Certaines radios envoient un numéro interne à la place du titre.
    return !artist.empty() && !title.empty() && artist != title && title.find('_') == std::string::npos;
}

bool fromFile(const std::string& path, Song& s)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    std::string t(10, '\0');
    if (fread(&t[0], 1, 10, f) == 10 && t.compare(0, 3, "ID3") == 0) {
        size_t n = (t[6] & 127) << 21 | (t[7] & 127) << 14 | (t[8] & 127) << 7 | (t[9] & 127);
        n = std::min(n, (size_t)3 * 1024 * 1024);
        t.resize(10 + n);
        t.resize(10 + fread(&t[10], 1, n, f));
        parseId3(t, s);
    }
    fclose(f);
    if (!s.info.any) {  // pas d'étiquette : on se sert du nom du fichier
        size_t a = path.rfind('/');
        std::string name = path.substr(a == std::string::npos ? 0 : a + 1);
        name = name.substr(0, name.rfind('.'));
        if (!splitTitle(name, s.info.sub, s.info.title)) {
            s.info.title = name;
            s.info.sub.clear();
        }
        s.info.any = true;
    }
    return true;
}

static json_t* get(const std::string& url)
{
    net::Request q;
    q.url = url;
    q.media = true;
    q.timeoutS = 12;
    q.headers = {"User-Agent: ALXamz/1.0 (Nintendo 3DS homebrew)", "Accept: application/json"};
    net::Response r = net::send(q);
    return r.ok() ? json_loadb(r.body.data(), r.body.size(), 0, nullptr) : nullptr;
}
static std::string str(const json_t* o, const char* k)
{
    const char* s = json_string_value(json_object_get(o, k));
    return s ? trim(s) : "";
}

bool fromRadioFrance(const std::string& url, long long nowMs, Song& s)
{
    static const struct { const char* key; int id; } R[] = {{"/fiprock", 64}, {"/fipjazz", 65}, {"/fipgroove", 66}, {"/fipworld", 69}, {"/fipnouveautes", 70}, {"/fipreggae", 71}, {"/fipelectro", 74},
                                                            {"/fip-", 7}, {"/fip/", 7}, {"/franceinter", 1}, {"/franceinfo", 2}, {"/francemusique", 4}, {"/franceculture", 5}, {"/mouv", 6}};
    if (url.find("radiofrance.fr") == std::string::npos) return false;
    int id = 0;
    for (auto& r : R)
        if (!id && url.find(r.key) != std::string::npos) id = r.id;
    if (!id) return false;
    json_t* j = get("https://api.radiofrance.fr/livemeta/pull/" + std::to_string(id));
    const char* k;
    json_t *v, *best = nullptr;
    // L'heure de la 3DS est l'heure locale : on utilise celle d'Internet.
    const long long now = nowMs > 0 ? nowMs / 1000 : (long long)time(nullptr);
    s.info = NowPlaying();
    int depth = -1;
    json_object_foreach(json_object_get(j, "steps"), k, v)
    {
        long long a = (long long)json_number_value(json_object_get(v, "start")), e = (long long)json_number_value(json_object_get(v, "end"));
        int d = (int)json_number_value(json_object_get(v, "depth"));
        if (a <= now && e > now && d > depth) {
            best = v;
            depth = d;
        }
    }
    s.againInMs = 30000;
    if (best) {
        s.info.title = str(best, "title");
        for (const char* f : {"authors", "performers", "titleConcept", "composers"})
            if (s.info.sub.empty()) s.info.sub = str(best, f);
        std::string album = str(best, "titreAlbum");
        if (!album.empty()) s.info.sub += (s.info.sub.empty() ? "" : " - ") + album;
        s.info.image = str(best, "visual");
        if (s.info.image.size() == 36) s.info.image = "https://www.radiofrance.fr/pikapi/images/" + s.info.image + "/300x300";
        else if (s.info.image.compare(0, 4, "http") != 0) s.info.image.clear();
        s.info.provider = str(best, "embedType") == "song" ? "song" : "";
        s.info.any = !s.info.title.empty();
        long long left = ((long long)json_number_value(json_object_get(best, "end")) - now) * 1000 + 3000;
        if (s.info.provider == "song") s.againInMs = std::max(8000LL, std::min(left, 120000LL));
    }
    json_decref(j);
    LOG("morceau: radio france %d, %s", id, s.info.any ? "trouve" : "rien");
    return true;
}

bool complete(NowPlaying& n)
{
    if (n.title.empty() || !n.image.empty()) return !n.image.empty();
    std::string artist = n.sub.substr(0, n.sub.find(" - ")), title = n.title.substr(0, n.title.find(" ("));
    json_t* j = get("https://api.deezer.com/search?limit=1&q=" + urlEncode(trim(artist + " " + title)));
    json_t *t = json_array_get(json_object_get(j, "data"), 0), *a = json_object_get(t, "artist");
    // Le résultat doit correspondre : mieux vaut aucune pochette qu'une mauvaise.
    std::string gotT = normalizeCommand(str(t, "title")), gotA = normalizeCommand(str(a, "name")), wantT = normalizeCommand(title), wantA = normalizeCommand(artist);
    bool okT = !gotT.empty() && (gotT.find(wantT) != std::string::npos || wantT.find(gotT.substr(0, gotT.find(" ("))) != std::string::npos);
    bool okA = wantA.empty() || (!gotA.empty() && (gotA.find(wantA) != std::string::npos || wantA.find(gotA) != std::string::npos));
    bool ok = okT && okA;
    if (ok) {
        n.image = str(json_object_get(t, "album"), DEEZER_COVER);
        if (n.sub.empty()) n.sub = str(a, "name");
        if (!n.lengthMs) n.lengthMs = (long long)json_number_value(json_object_get(t, "duration")) * 1000;
    }
    json_decref(j);
    LOG("morceau: deezer %s", ok ? "trouve" : "sans resultat");
    return ok && !n.image.empty();
}
} // namespace music
