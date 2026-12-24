#include "player.h"
#include "log.h"
#include "music.h"
#include "platform.h"
#include "util.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <curl/curl.h>
#include <deque>
#include <fdk-aac/aacdecoder_lib.h>
#include <algorithm>
#include <strings.h>
#include <vector>
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"

namespace player {
constexpr size_t FULL = 384 * 1024;  // tampon réseau

// ---------------------------------------------------------------- Téléchargement
struct Fetch {
    CURL* h = nullptr;
    curl_slist* hdr = nullptr;
    std::string buf, type, url, icy;
    bool done = false, paused = false, allCa = false;
    CURLcode rc = CURLE_OK;
    long status = 0;
    long long length = -1, from = 0;
    size_t icyEvery = 0, icyLeft = 0, icyMeta = 0;
};
static CURLM* s_multi = nullptr;

static size_t onData(char* p, size_t s, size_t n, void* u)
{
    Fetch& f = *(Fetch*)u;
    if (f.buf.size() > FULL) {
        f.paused = true;
        return CURL_WRITEFUNC_PAUSE;
    }
    size_t len = s * n;
    if (!f.icyEvery) {
        f.buf.append(p, len);
        return len;
    }
    for (size_t i = 0; i < len;) {  // titres glissés dans le son (protocole ICY)
        if (f.icyMeta) {
            size_t k = std::min(f.icyMeta, len - i);
            f.icy.append(p + i, k);
            i += k;
            f.icyMeta -= k;
        } else if (f.icyLeft) {
            size_t k = std::min(f.icyLeft, len - i);
            f.buf.append(p + i, k);
            i += k;
            f.icyLeft -= k;
        } else {
            f.icyMeta = (unsigned char)p[i++] * 16;
            f.icyLeft = f.icyEvery;
            if (f.icyMeta) f.icy.clear();
        }
    }
    return len;
}

static size_t onHead(char* p, size_t s, size_t n, void* u)
{
    Fetch& f = *(Fetch*)u;
    std::string h(p, s * n);
    if (h.compare(0, 5, "HTTP/") == 0 || h.compare(0, 4, "ICY ") == 0) {
        size_t sp = h.find(' ');
        f.status = sp == std::string::npos ? 0 : atol(h.c_str() + sp);
        f.icyEvery = 0;
    } else if (strncasecmp(h.c_str(), "content-type:", 13) == 0) f.type = trim(h.substr(13));
    else if (strncasecmp(h.c_str(), "content-length:", 15) == 0) f.length = atoll(h.c_str() + 15);
    else if (strncasecmp(h.c_str(), "icy-metaint:", 12) == 0) f.icyEvery = f.icyLeft = atoi(h.c_str() + 12);
    return s * n;
}

static void closeFetch(Fetch& f)
{
    if (f.h) {
        curl_multi_remove_handle(s_multi, f.h);
        curl_easy_cleanup(f.h);
        curl_slist_free_all(f.hdr);
    }
    f = Fetch();
}

static void openFetch(Fetch& f, const std::string& url, bool icy, bool allCa = false, long long from = 0)
{
    closeFetch(f);
    f.url = url;
    f.allCa = allCa;
    f.from = from;
    f.h = curl_easy_init();
    if (icy) f.hdr = curl_slist_append(nullptr, "Icy-MetaData: 1");
    curl_easy_setopt(f.h, CURLOPT_URL, url.c_str());
    if (from > 0) curl_easy_setopt(f.h, CURLOPT_RANGE, (std::to_string(from) + "-").c_str());
    curl_easy_setopt(f.h, CURLOPT_HTTPHEADER, f.hdr);
    curl_easy_setopt(f.h, CURLOPT_USERAGENT, "Mozilla/5.0 (Nintendo 3DS) ALXamz");
    curl_easy_setopt(f.h, CURLOPT_WRITEFUNCTION, onData);
    curl_easy_setopt(f.h, CURLOPT_WRITEDATA, &f);
    curl_easy_setopt(f.h, CURLOPT_HEADERFUNCTION, onHead);
    curl_easy_setopt(f.h, CURLOPT_HEADERDATA, &f);
    curl_easy_setopt(f.h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(f.h, CURLOPT_MAXREDIRS, 8L);
    curl_easy_setopt(f.h, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(f.h, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(f.h, CURLOPT_HTTP09_ALLOWED, 1L);
    curl_easy_setopt(f.h, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(f.h, CURLOPT_BUFFERSIZE, 32768L);
    curl_easy_setopt(f.h, CURLOPT_NOSIGNAL, 1L);
    if (*CA_FILE) curl_easy_setopt(f.h, CURLOPT_CAINFO, allCa ? CA_ALL : CA_FILE);
    curl_multi_add_handle(s_multi, f.h);
}

static void pumpFetch(Fetch& f, int waitMs)
{
    if (f.paused && f.buf.size() < FULL / 2) {
        f.paused = false;
        curl_easy_pause(f.h, CURLPAUSE_CONT);
    }
    int run = 0, left = 0;
    curl_multi_perform(s_multi, &run);
    while (CURLMsg* m = curl_multi_info_read(s_multi, &left))
        if (m->msg == CURLMSG_DONE && m->easy_handle == f.h) {
            f.rc = m->data.result;
            char* eff = nullptr;
            curl_easy_getinfo(f.h, CURLINFO_EFFECTIVE_URL, &eff);
            if (eff) f.url = eff;
            f.done = true;
            // Site signé par une autorité hors de la petite liste : on réessaie avec la liste complète.
            if (f.rc == CURLE_PEER_FAILED_VERIFICATION && !f.allCa) {
                bool icy = f.hdr != nullptr;
                std::string u = f.url;
                openFetch(f, u, icy, true, f.from);
                return;
            }
        }
    if (waitMs) curl_multi_poll(s_multi, nullptr, 0, waitMs, nullptr);
}

// ---------------------------------------------------------------- MPEG-TS (morceaux HLS)
struct Ts {
    int pmt = -1, pid = -1;
    void feed(const std::string& in, std::string& out)
    {
        for (size_t p = 0; p + 188 <= in.size(); p += 188) {
            const unsigned char* b = (const unsigned char*)in.data() + p;
            if (b[0] != 0x47) {
                p -= 187;
                continue;
            }
            int id = (b[1] & 31) << 8 | b[2], start = b[1] & 0x40, o = 4;
            if (b[3] & 0x20) o += 1 + b[4];
            if (!(b[3] & 0x10) || o >= 188) continue;
            if (id == 0 && start) {
                const unsigned char* t = b + o + 1 + b[o];
                if (t + 12 <= b + 188) pmt = (t[10] & 31) << 8 | t[11];
            } else if (id == pmt && start) {
                const unsigned char* t = b + o + 1 + b[o];
                if (t + 12 > b + 188) continue;
                const unsigned char *end = t + 3 + ((t[1] & 15) << 8 | t[2]) - 4, *q = t + 12 + ((t[10] & 15) << 8 | t[11]);
                for (; q + 5 <= end && q + 5 <= b + 188; q += 5 + ((q[3] & 15) << 8 | q[4]))
                    if (q[0] == 0x0F || q[0] == 0x03 || q[0] == 0x04) {
                        pid = (q[1] & 31) << 8 | q[2];
                        break;
                    }
            } else if (id == pid) {
                if (start && o + 9 <= 188 && !b[o] && !b[o + 1] && b[o + 2] == 1) o += 9 + b[o + 8];
                if (o < 188) out.append((const char*)b + o, 188 - o);
            }
        }
    }
};

// Taille de l'étiquette ID3v2 en tête, 0 si absente.
static size_t id3Size(const std::string& s, size_t at = 0)
{
    if (s.size() < at + 10 || s.compare(at, 3, "ID3") != 0) return 0;
    const unsigned char* b = (const unsigned char*)s.data() + at;
    return 10 + ((b[6] & 127) << 21 | (b[7] & 127) << 14 | (b[8] & 127) << 7 | (b[9] & 127));
}

static std::string resolveUrl(const std::string& base, const std::string& u)
{
    if (u.find("://") != std::string::npos) return u;
    size_t host = base.find("://");
    if (host == std::string::npos) return u;
    if (u.compare(0, 2, "//") == 0) return base.substr(0, host + 1) + u;
    size_t root = base.find('/', host + 3), q = base.find('?');
    if (u[0] == '/') return base.substr(0, root) + u;
    size_t dir = base.rfind('/', q == std::string::npos ? std::string::npos : q);
    return (root == std::string::npos ? base + "/" : base.substr(0, dir + 1)) + u;
}

// ---------------------------------------------------------------- État partagé
static std::atomic<bool> s_quit{false}, s_pause{false}, s_change{false};
static std::atomic<int> s_seek{-1};  // position demandée en ms, -1 : rien
static std::deque<Track> s_queue;  // protégés par s_mutex
static std::deque<Event> s_events;
static Info s_info;
static platform::Mutex s_mutex;
struct Guard {
    Guard() { s_mutex.lock(); }
    ~Guard() { s_mutex.unlock(); }
};

static void emit(Event::Kind k, const Track& t, long long pos, const std::string& msg = "")
{
    Guard g;
    Event e;
    e.kind = k;
    e.token = t.token;
    e.origin = t.origin;
    e.offsetMs = pos;
    e.message = msg;
    s_events.push_back(e);
}

// ---------------------------------------------------------------- Lecture d'un morceau
struct Deck {
    Track t;
    Fetch f;
    FILE* file = nullptr;
    std::string in;  // octets MP3 ou AAC à décoder
    size_t at = 0, tag = 0;  // tag : octets d'étiquette ID3 encore à sauter
    bool ended = false;
    // HLS
    bool hls = false, hlsLive = false, segment = false;
    std::string listUrl;
    std::deque<std::string> segs;
    std::vector<std::pair<std::string, int>> all;  // tous les morceaux d'un HLS non direct, avec leur durée en ms
    long long seq = -1, nextList = 0;
    int target = 6;
    Ts ts;
    // Décodage
    enum { Unknown, Mp3, Aac } codec = Unknown;
    mp3dec_t mp3;
    HANDLE_AACDECODER aac = nullptr;
    short pcm[2048 * 8];
    int have = 0, rate = 0, ch = 0, kbps = 0;
    long long played = 0, skip = 0;  // en images audio
    bool started = false, nearly = false;
    // Avance et retour
    std::string url;            // adresse finale, sans les listes de lecture
    long long size = 0, begin = 0, used = 0, lenMs = 0;  // octets : total, début du son, déjà décodés
    bool exact = false;         // durée lue dans le fichier (et pas estimée)
    std::string tagTitle, tagArtist;
    ~Deck()
    {
        closeFetch(f);
        if (file) fclose(file);
        if (aac) aacDecoder_Close(aac);
    }
};

static bool stopped() { return s_quit || s_change; }

// Attend la fin d'un petit téléchargement (listes).
static bool fetchAll(Fetch& f)
{
    long long end = platform::nowMs() + 20000;
    while (!f.done && !stopped() && platform::nowMs() < end) pumpFetch(f, 20);
    return f.done && f.rc == CURLE_OK && f.status < 400;
}

static bool readHlsList(Deck& d, std::string& err)
{
    for (int hop = 0; hop < 3; hop++) {
        Fetch l;
        openFetch(l, d.listUrl, false);
        if (!fetchAll(l)) {
            err = "liste de lecture inaccessible";
            closeFetch(l);
            return false;
        }
        std::string body = l.buf, base = l.url;
        closeFetch(l);
        long long seq = 0;
        bool master = false, endList = false, key = false;
        int bestBw = 0, bw = 0;
        std::string best;
        std::vector<std::string> segs;
        std::vector<int> durs;
        int dur = 0;
        for (size_t p = 0; p < body.size();) {
            size_t e = body.find('\n', p);
            if (e == std::string::npos) e = body.size();
            std::string s = trim(body.substr(p, e - p));
            p = e + 1;
            if (s.empty()) continue;
            if (s[0] == '#') {
                if (s.compare(0, 18, "#EXT-X-STREAM-INF:") == 0) {
                    master = true;
                    size_t b = s.find("BANDWIDTH=");
                    bw = b == std::string::npos ? 1 : atoi(s.c_str() + b + 10);
                } else if (s.compare(0, 22, "#EXT-X-MEDIA-SEQUENCE:") == 0) seq = atoll(s.c_str() + 22);
                else if (s.compare(0, 22, "#EXT-X-TARGETDURATION:") == 0) d.target = std::max(1, atoi(s.c_str() + 22));
                else if (s.compare(0, 14, "#EXT-X-ENDLIST") == 0) endList = true;
                else if (s.compare(0, 8, "#EXTINF:") == 0) dur = (int)(atof(s.c_str() + 8) * 1000);
                else if (s.compare(0, 11, "#EXT-X-KEY:") == 0 && s.find("METHOD=NONE") == std::string::npos) key = true;
                else if (s.compare(0, 11, "#EXT-X-MAP:") == 0) {
                    err = "format non pris en charge (fMP4)";
                    return false;
                }
            } else if (master) {  // meilleure qualité jusqu'à 200 kbit/s
                if (best.empty() || (bw <= 200000 && (bw > bestBw || bestBw > 200000)) || (bestBw > 200000 && bw < bestBw)) {
                    best = resolveUrl(base, s);
                    bestBw = bw;
                }
            } else
            {
                segs.push_back(resolveUrl(base, s));
                durs.push_back(dur);
            }
        }
        if (master) {
            d.listUrl = best;
            continue;
        }
        if (key) {
            err = "musique protégée (chiffrée)";
            return false;
        }
        d.hlsLive = !endList;
        if (endList && d.all.empty())
            for (size_t i = 0; i < segs.size(); i++) {
                d.all.push_back({segs[i], durs[i]});
                d.lenMs += durs[i];
                d.exact = true;
            }
        long long first = d.seq < 0 && d.hlsLive && segs.size() > 3 ? seq + (long long)segs.size() - 3 : std::max(d.seq, seq);
        for (size_t i = 0; i < segs.size(); i++)
            if (seq + (long long)i >= first) d.segs.push_back(segs[i]);
        d.seq = std::max(first, seq + (long long)segs.size());
        d.nextList = platform::nowMs() + d.target * 700;
        return true;
    }
    err = "liste de lecture illisible";
    return false;
}

// Ouvre la source et suit les listes de lecture jusqu'au vrai son.
static bool open(Deck& d, std::string& err)
{
    std::string url = d.t.url;
    if (url.find("://") == std::string::npos || url.compare(0, 5, "sdmc:") == 0) {
        d.file = fopen(url.c_str(), "rb");
        if (!d.file) err = "fichier introuvable";
        else {
            fseek(d.file, 0, SEEK_END);
            d.size = ftell(d.file);
            fseek(d.file, 0, SEEK_SET);
        }
        return d.file != nullptr;
    }
    for (int hop = 0; hop < 5; hop++) {
        openFetch(d.f, url, true);
        long long end = platform::nowMs() + 20000;
        while (!stopped() && !d.f.done && d.f.buf.size() < 2048 && platform::nowMs() < end) pumpFetch(d.f, 20);
        if (stopped()) return false;
        if (d.f.status >= 400 || (d.f.buf.empty() && (d.f.done || platform::nowMs() >= end))) {
            err = d.f.status >= 400 ? "le serveur répond HTTP " + std::to_string(d.f.status) : d.f.rc != CURLE_OK ? curl_easy_strerror(d.f.rc) : "aucun son reçu";
            return false;
        }
        const std::string& b = d.f.buf;
        LOG("lecteur: type '%s', http %ld", d.f.type.c_str(), d.f.status);
        size_t h = b.find("http");
        if (b.compare(0, 7, "#EXTM3U") == 0 && (b.find("#EXT-X-") != std::string::npos)) {
            char* eff = nullptr;
            curl_easy_getinfo(d.f.h, CURLINFO_EFFECTIVE_URL, &eff);
            d.listUrl = eff ? eff : url;
            closeFetch(d.f);
            d.hls = true;
            return readHlsList(d, err);
        }
        bool list = b.compare(0, 7, "#EXTM3U") == 0 || b.compare(0, 10, "[playlist]") == 0 || (h == 0) || strstr(d.f.type.c_str(), "mpegurl") || strstr(d.f.type.c_str(), "scpls");
        if (!list) {
            d.url = url;
            if (d.f.length > 0 && !d.f.icyEvery) d.size = d.f.length;
            return true;
        }
        if (h == std::string::npos) {
            err = "liste de lecture vide";
            return false;
        }
        url = trim(b.substr(h, b.find_first_of("\r\n", h) - h));
    }
    err = "trop de listes de lecture";
    return false;
}

static bool fill(Deck& d, std::string& err)
{
    if (d.at > 65536) {
        d.in.erase(0, d.at);
        d.at = 0;
    }
    if (d.in.size() - d.at > 65536) {
        if (d.f.h) pumpFetch(d.f, 0);
        return true;
    }
    if (d.file) {
        char b[8192];
        size_t n = fread(b, 1, sizeof(b), d.file);
        d.in.append(b, n);
        d.ended = n == 0;
        return true;
    }
    if (!d.hls) {
        pumpFetch(d.f, 0);
        d.in += d.f.buf;
        d.f.buf.clear();
        d.ended = d.f.done;
        return true;
    }
    if (d.segment) {
        pumpFetch(d.f, 0);
        if (!d.f.done) return true;
        d.segment = false;
        if (d.f.rc == CURLE_OK && d.f.status < 400) {
            if (!d.f.buf.empty() && d.f.buf[0] == 0x47) d.ts.feed(d.f.buf, d.in);
            else d.in += d.f.buf.substr(std::min(id3Size(d.f.buf), d.f.buf.size()));
        }
        closeFetch(d.f);
    }
    if (!d.segs.empty()) {
        openFetch(d.f, d.segs.front(), false);
        d.segs.pop_front();
        d.segment = true;
    } else if (!d.hlsLive) d.ended = true;
    else if (platform::nowMs() >= d.nextList) return readHlsList(d, err);
    return true;
}

// Décode un bloc dans d.pcm. 1 : du son ; 0 : il manque des données ; -1 : illisible.
static int decode(Deck& d)
{
    if (d.tag) {
        size_t k = std::min(d.tag, d.in.size() - d.at);
        d.at += k;
        d.tag -= k;
        if (d.tag) return d.ended ? -1 : 0;
    }
    size_t n = d.in.size() - d.at;
    if (size_t t = d.codec == Deck::Unknown ? id3Size(d.in, d.at) : 0) {
        if (n < t && n < 16384 && !d.ended) return 0;  // titre et artiste sont au début
        music::Song song;
        if (music::parseId3(d.in.substr(d.at, std::min(t, (size_t)65536)), song)) {
            d.tagTitle = song.info.title;
            d.tagArtist = song.info.sub;
        }
        d.begin = t;
        if (n < t) {  // étiquette incomplète (pochette) : on jette ce qui est déjà là
            if (d.ended) return -1;
            d.tag = t - n;
            d.at += n;
            return 0;
        }
        d.at += t;
        n -= t;
    }
    if (n < 4096 && !d.ended) return 0;
    if (n < 8) return d.ended ? -2 : 0;
    const unsigned char* p = (const unsigned char*)d.in.data() + d.at;
    if (d.codec == Deck::Unknown) {
        if (n > 8 && memcmp(p + 4, "ftyp", 4) == 0) return -1;
        size_t i = 0;
        for (; i + 7 < n && d.codec == Deck::Unknown; i++) {
            if (p[i] != 0xFF || (p[i + 1] & 0xE0) != 0xE0) continue;
            if ((p[i + 1] & 0xF6) == 0xF0) {  // ADTS : on vérifie que la trame suivante est bien là
                size_t len = (p[i + 3] & 3) << 11 | p[i + 4] << 3 | p[i + 5] >> 5;
                if (len > 7 && i + len + 1 < n && p[i + len] == 0xFF && (p[i + len + 1] & 0xF6) == 0xF0) d.codec = Deck::Aac;
            } else if ((p[i + 1] & 6) == 2 && (p[i + 2] >> 4) != 15 && (p[i + 2] >> 4) != 0 && (p[i + 2] >> 2 & 3) != 3) d.codec = Deck::Mp3;
            if (d.codec != Deck::Unknown) break;
        }
        d.at += i;
        if (d.codec == Deck::Unknown) return d.at > 200000 || d.ended ? -1 : 0;
        if (d.codec == Deck::Mp3) mp3dec_init(&d.mp3);
        else {
            d.aac = aacDecoder_Open(TT_MP4_ADTS, 1);
            aacDecoder_SetParam(d.aac, AAC_PCM_MAX_OUTPUT_CHANNELS, sink::channels());  // en 5.1, l'AAC garde ses six voies
        }
        LOG("lecteur: codec %s", d.codec == Deck::Mp3 ? "mp3" : "aac");
        p = (const unsigned char*)d.in.data() + d.at;
        n = d.in.size() - d.at;
    }
    if (d.codec == Deck::Mp3) {
        mp3dec_frame_info_t fi;
        int s = mp3dec_decode_frame(&d.mp3, p, (int)n, d.pcm, &fi);
        d.at += fi.frame_bytes;
        if (!fi.frame_bytes) return d.ended ? -2 : 0;
        if (!s) return 2;
        d.have = s;
        d.rate = fi.hz;
        d.ch = fi.channels;
        d.kbps = fi.bitrate_kbps;
        return 1;
    }
    UCHAR* ptr = (UCHAR*)p;
    UINT size = n > 8192 ? 8192 : n, valid = size;
    aacDecoder_Fill(d.aac, &ptr, &size, &valid);
    d.at += size - valid;
    AAC_DECODER_ERROR e = aacDecoder_DecodeFrame(d.aac, d.pcm, sizeof(d.pcm) / 2, 0);
    if (e == AAC_DEC_NOT_ENOUGH_BITS) return size == valid && d.ended ? -2 : size == valid ? 0 : 2;
    if (e != AAC_DEC_OK) return 2;
    CStreamInfo* si = aacDecoder_GetStreamInfo(d.aac);
    if (!si || si->numChannels < 1) return 2;
    d.have = si->frameSize;
    d.rate = si->sampleRate;
    d.ch = si->numChannels;
    return 1;
}

// Durée totale : lue dans l'en-tête « Xing » d'un MP3, sinon estimée d'après le débit.
static void measure(Deck& d, const std::string& frame, int kbps)
{
    if (d.exact || d.size <= 0) return;
    size_t x = frame.find("Xing");
    if (x == std::string::npos) x = frame.find("Info");
    if (d.codec == Deck::Mp3 && d.used == 0 && x != std::string::npos && x + 12 <= frame.size() && (frame[x + 7] & 1)) {
        const unsigned char* b = (const unsigned char*)frame.data() + x + 8;
        long long frames = (long long)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3];
        d.lenMs = frames * d.have * 1000 / d.rate;
        d.exact = d.lenMs > 0;
        return;
    }
    if (d.codec == Deck::Mp3 && kbps > 0 && !d.lenMs) d.lenMs = (d.size - d.begin) * 8 / kbps;
    if (d.codec == Deck::Aac && d.used > 60000 && !d.lenMs && d.played > 0) d.lenMs = (d.size - d.begin) * (d.played * 1000 / d.rate) / d.used;
}

static bool canSeek(const Deck& d) { return d.lenMs > 1000 && d.codec != Deck::Unknown && d.rate > 0 && (d.file || (d.hls ? !d.hlsLive : d.size > 0)); }

static bool jump(Deck& d, long long ms, std::string& err)
{
    ms = std::max(0LL, std::min(ms, d.lenMs - 500));
    long long at = ms;  // position réellement atteinte ; le reste est sauté en décodant
    d.ended = false;
    if (d.hls) {
        size_t i = 0;
        at = 0;
        while (i + 1 < d.all.size() && at + d.all[i].second <= ms) at += d.all[i++].second;
        closeFetch(d.f);
        d.segment = false;
        d.segs.clear();
        for (; i < d.all.size(); i++) d.segs.push_back(d.all[i].first);
    } else {
        long long off = d.begin + (d.size - d.begin) * ms / d.lenMs;
        if (d.file) fseek(d.file, (long)off, SEEK_SET);
        else {
            openFetch(d.f, d.url, false, false, off);
            long long end = platform::nowMs() + 15000;
            while (!stopped() && !d.f.done && d.f.buf.empty() && platform::nowMs() < end) pumpFetch(d.f, 20);
            if (d.f.status >= 400 || d.f.buf.empty()) {
                err = "impossible de se déplacer dans ce morceau";
                return false;
            }
            if (d.f.status == 200) at = 0;  // le serveur repart du début
        }
    }
    d.in.clear();
    d.at = d.tag = 0;
    d.have = 0;
    d.nearly = false;
    d.played = at * d.rate / 1000;
    d.skip = (ms - at) * d.rate / 1000;
    if (d.codec == Deck::Mp3) mp3dec_init(&d.mp3);
    else aacDecoder_SetParam(d.aac, AAC_TPDEC_CLEAR_BUFFER, 1);
    sink::reset();
    LOG("lecteur: position %lld s", ms / 1000);
    return true;
}

static std::string icyTitle(const std::string& m)
{
    size_t a = m.find("StreamTitle='");
    if (a == std::string::npos) return "";
    size_t e = m.find("';", a + 13);
    std::string s = trim(m.substr(a + 13, e == std::string::npos ? std::string::npos : e - a - 13));
    for (size_t i = 0; i < s.size(); i++) {  // certaines radios envoient du latin-1
        unsigned char c = s[i];
        if (c >= 0xC2 && i + 1 < s.size() && ((unsigned char)s[i + 1] & 0xC0) == 0x80) i++;
        else if (c >= 0x80) {
            std::string u;
            for (unsigned char x : s) {
                if (x < 0x80) u += (char)x;
                else {
                    u += (char)(0xC0 | x >> 6);
                    u += (char)(0x80 | (x & 63));
                }
            }
            return u;
        }
    }
    return s;
}

// Radio coupée (Wi-Fi, serveur) : on se rebranche au lieu de s'arrêter.
static bool reconnect(Deck& d, std::string& err)
{
    LOG("lecteur: radio coupee, reconnexion");
    closeFetch(d.f);
    d.in.clear();
    d.at = d.tag = 0;
    d.have = 0;
    d.ended = d.segment = d.hls = false;
    d.segs.clear();
    d.seq = -1;
    d.ts = Ts();
    if (d.aac) aacDecoder_Close(d.aac);
    d.aac = nullptr;
    d.codec = Deck::Unknown;
    return open(d, err);
}

// Sons d'ambiance : du bruit filtré, sans fichier ni Internet.
struct Synth {
    int kind;  // 0 pluie, 1 vagues, 2 vent, 3 bruit blanc, 4 bruit brun, 5 cheminée
    unsigned seed = 12345;
    float low[2] = {0, 0}, slow[2] = {0, 0}, drop = 0, t = 0, gust = 0.5f, aim = 0.5f;
    float noise()
    {
        seed = seed * 1664525u + 1013904223u;
        return (int)seed / 2147483648.0f;
    }
    void fill(short* out, int frames, int rate)
    {
        for (int i = 0; i < frames; i++) {
            t += 1.0f / rate;
            if (t > 3600) t = 0;
            if ((seed & 0x3FFF) == 0) aim = 0.25f + 0.75f * std::fabs(noise());
            gust += (aim - gust) * 0.00004f;
            if (kind == 0 && noise() > 0.9994f) drop = 0.5f * std::fabs(noise());
            if (kind == 5 && noise() > 0.99965f) drop = std::fabs(noise());
            drop *= kind == 5 ? 0.985f : 0.97f;
            for (int c = 0; c < 2; c++) {
                float n = noise(), v = 0;
                low[c] += (n - low[c]) * (kind == 2 ? 0.03f + 0.05f * gust : 0.12f);
                slow[c] = slow[c] * 0.996f + n * 0.03f;
                switch (kind) {
                case 0: v = (n - low[c]) * 0.16f + low[c] * 0.35f + drop * n * 0.5f; break;
                case 1: {
                    float w = 0.5f + 0.5f * std::sin(t * 0.55f + c * 0.3f);
                    v = low[c] * (0.12f + 0.9f * w * w * w) + slow[c] * 0.5f;
                    break;
                }
                case 2: v = low[c] * (0.3f + 1.6f * gust); break;
                case 3: v = n * 0.16f; break;
                case 4: v = slow[c] * 1.1f; break;
                case 5: v = slow[c] * 0.55f + drop * n * 0.7f; break;
                }
                out[i * 2 + c] = (short)(std::fmax(-1, std::fmin(1, v)) * 26000);
            }
        }
    }
};

static void playSynth(const Track& t)
{
    static const char* K[] = {"pluie", "vagues", "vent", "blanc", "brun", "feu"};
    Synth s;
    s.kind = 0;
    for (int i = 0; i < 6; i++)
        if (t.url == std::string("synth:") + K[i]) s.kind = i;
    static short pcm[2048];
    long long frames = 0;
    bool paused = false, full = false;
    while (!stopped()) {
        if (s_pause != paused) sink::pause(paused = s_pause);
        if (!paused) {
            if (!full) s.fill(pcm, 1024, 32000);
            full = !sink::write(pcm, 1024, 32000, 2);
            if (!full) frames += 1024;
        }
        if (paused || full) platform::sleepMs(paused ? 30 : 8);
        Guard g;
        s_info.state = paused ? Paused : Playing;
        s_info.posMs = std::max(0LL, frames * 1000 / 32000 - sink::bufferedMs());
    }
}

static void playTrack(const Track& t)
{
    if (t.origin == Ambience) {
        if (sink::ready()) return playSynth(t);
        return emit(Event::Failed, t, 0, "il manque le fichier dspfirm.cdc (lance DSP1 une fois)");
    }
    Deck* d = new Deck;
    d->t = t;
    std::string err;
    bool ok = false, paused = false;
    if (!sink::ready()) err = "il manque le fichier dspfirm.cdc (lance DSP1 une fois)";
    else ok = open(*d, err);
    long long pos = 0, starve = platform::nowMs(), lastTry = 0;
    int tries = 0;
    auto retry = [&]() {  // 6 essais, de plus en plus espacés ; remis à zéro après une minute sans souci
        if (t.origin != Radio || !d->started) return false;
        if (platform::nowMs() - lastTry > 60000) tries = 0;
        while (tries < 6 && !stopped()) {
            for (int i = 0; i < 10 * (1 + 2 * tries) && !stopped(); i++) platform::sleepMs(100);
            tries++;
            lastTry = platform::nowMs();
            std::string e;
            if (!stopped() && reconnect(*d, e)) {
                starve = platform::nowMs();
                return true;
            }
        }
        return false;
    };
    d->skip = -1;
    while (ok && !stopped()) {
        int want = s_seek.exchange(-1);
        if (want >= 0 && canSeek(*d)) {
            if (!(ok = jump(*d, want, err))) break;
            starve = platform::nowMs();
            Guard g;
            s_info.posMs = want;
        }
        if (s_pause != paused) {
            paused = s_pause;
            sink::pause(paused);
            Guard g;
            s_info.state = paused ? Paused : d->started ? Playing : Loading;
        }
        if (paused) {
            if (d->f.h) pumpFetch(d->f, 0);
            platform::sleepMs(30);
            continue;
        }
        if (!(ok = fill(*d, err))) break;
        if (!d->have) {
            const size_t before = d->at;
            int r = decode(*d);
            if (r == -2) {  // fin du morceau ; une radio, elle, ne finit jamais
                if (retry()) continue;
                break;
            }
            if (r == -1) {
                err = "format audio non pris en charge";
                ok = false;
                break;
            }
            if (r == 0) {
                if (platform::nowMs() - starve > (t.origin == Radio ? 12000 : 25000)) {
                    if (retry()) continue;
                    err = "le flux s'est arrêté";
                    ok = false;
                }
                platform::sleepMs(8);
                continue;
            }
            starve = platform::nowMs();
            if (r == 2) {
                d->used += d->at - before;
                continue;
            }
            measure(*d, d->in.substr(before, std::min(d->at - before, (size_t)400)), d->kbps);
            d->used += d->at - before;
            if (d->skip < 0) d->skip = t.offsetMs * d->rate / 1000;
            if (d->skip >= d->have) {  // reprise au milieu d'un morceau
                d->skip -= d->have;
                d->played += d->have;
                d->have = 0;
                continue;
            }
        }
        if (!sink::write(d->pcm, d->have, d->rate, d->ch)) {
            platform::sleepMs(8);
            starve = platform::nowMs();
        } else {
            d->played += d->have;
            d->have = 0;
        }
        pos = std::max(0LL, d->played * 1000 / d->rate - sink::bufferedMs());
        if (!d->started && sink::bufferedMs() > 150) {
            d->started = true;
            emit(Event::Started, t, pos);
        }
        if (d->started && !d->nearly && ((!d->hls && d->f.done) || (d->file && d->ended))) {
            d->nearly = true;
            emit(Event::NearlyFinished, t, pos);
        }
        Guard g;
        s_info.state = d->started ? Playing : Loading;
        if (s_seek < 0) s_info.posMs = pos;
        s_info.lenMs = d->lenMs;
        s_info.seekable = canSeek(*d);
        s_info.tagTitle = d->tagTitle;
        s_info.tagArtist = d->tagArtist;
        if (!d->f.icy.empty() && !d->f.icyMeta) s_info.live = icyTitle(d->f.icy);
    }
    if (!stopped() && ok)
        while (sink::bufferedMs() > 40 && !stopped()) platform::sleepMs(20);
    if (!stopped()) {
        LOG("lecteur: %s %s", ok ? "fini" : "echec", err.c_str());
        emit(ok ? Event::Finished : Event::Failed, t, pos, err);
    } else if (!s_quit)
        emit(Event::Skipped, t, pos);
    delete d;
}

static void run(void*)
{
    s_multi = curl_multi_init();
    while (!s_quit) {
        Track t;
        bool have = false;
        {
            Guard g;
            if (s_change) sink::reset();
            s_change = false;
            if (!s_queue.empty()) {
                t = s_queue.front();
                s_queue.pop_front();
                have = true;
                s_pause = false;
                s_seek = -1;
                s_info = Info();
                s_info.state = Loading;
                s_info.track = t;
            } else
                s_info = Info();
        }
        if (have) playTrack(t);
        else platform::sleepMs(30);
    }
    sink::reset();
    curl_multi_cleanup(s_multi);
}

static platform::Thread* s_thread = nullptr;
bool init()
{
    s_thread = platform::startThread(run, 160 * 1024, platform::Sound);
    return s_thread != nullptr;
}
void shutdown()
{
    s_quit = true;
    platform::joinThread(s_thread);
    s_thread = nullptr;
}
void play(const Track& t)
{
    Guard g;
    s_queue.clear();
    s_queue.push_back(t);
    s_change = true;
    s_info.state = Loading;
}
void enqueue(const Track& t)
{
    Guard g;
    s_queue.push_back(t);
}
void clearQueue()
{
    Guard g;
    s_queue.clear();
}
void pause(bool on) { s_pause = on; }
void seek(long long ms) { s_seek = (int)std::max(0LL, ms); }
void stop()
{
    Guard g;
    s_queue.clear();
    s_change = true;
    s_pause = false;
}
Info info()
{
    Guard g;
    return s_info;
}
bool poll(Event& e)
{
    Guard g;
    if (s_events.empty()) return false;
    e = s_events.front();
    s_events.pop_front();
    return true;
}
} // namespace player
