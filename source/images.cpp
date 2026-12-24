#include "images.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include <cmath>
#include <cstdio>
#include <deque>
#include <list>
#include <map>
#include <memory>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_image.h"
#pragma GCC diagnostic pop

namespace images {
#ifdef PC_APP
constexpr long long MAX_PIXELS = 60000000;
#else
constexpr long long MAX_PIXELS = 8000000;  // environ 24 Mo une fois décodée
#endif
constexpr float MAX_ZOOM = 1;  // une petite image n'est jamais agrandie : ce serait flou pour rien
constexpr size_t MAX_FILE = 12 * 1024 * 1024;

typedef std::shared_ptr<Picture> Shared;
struct Task {
    int slot, ticket;
    Source src;
    std::string key;
};
static platform::Mutex s_mutex;  // protège tout ce qui suit
static std::deque<Task> s_todo;
static std::deque<std::pair<int, Shared>> s_ready;
static std::map<int, int> s_ticket;  // dernière demande de chaque emplacement
static std::list<std::pair<std::string, Shared>> s_cache;  // la plus récente en tête
static size_t s_cacheBytes = 0, s_cacheMax = 0;
static std::vector<std::string> s_working;
static int s_density = 1;
static volatile bool s_quit = false;
static int s_good = 0, s_bad = 0;
static std::string s_why;                // dernier échec : site et raison
static std::vector<platform::Thread*> s_threads;

struct Guard {
    Guard() { s_mutex.lock(); }
    ~Guard() { s_mutex.unlock(); }
};

// Une dimension : pour chaque pixel final, premier pixel source et poids (sur 256) de chaque pixel couvert.
struct Axis {
    std::vector<int> from;
    std::vector<unsigned short> weight;
    int span;
    Axis(float start, float step, int n, int limit) : span((int)std::ceil(step) + 1)
    {
        from.resize(n);
        weight.assign(n * span, 0);
        for (int i = 0; i < n; i++) {
            const float a = start + i * step, b = a + step;
            from[i] = std::min((int)a, limit - 1);
            for (int k = 0; k < span; k++) {
                const float c = std::fmin(from[i] + k + 1, b) - std::fmax(from[i] + k, a);
                if (c > 0 && from[i] + k < limit) weight[i * span + k] = (unsigned short)(c * 256 + 0.5f);
            }
        }
    }
};

bool decode(const std::string& d, const Source& q, Picture& out)
{
    int w = 0, h = 0, n = 0;
    const stbi_uc* p = (const stbi_uc*)d.data();
    if (!stbi_info_from_memory(p, d.size(), &w, &h, &n) || w < 1 || h < 1 || (long long)w * h > MAX_PIXELS) {
        LOG("image: refusee (%dx%d)", w, h);
        return false;
    }
    const int comp = n == 2 || n == 4 ? 4 : 3;  // 3 octets par pixel suffisent sans transparence
    stbi_uc* s = stbi_load_from_memory(p, d.size(), &w, &h, &n, comp);
    if (!s) return false;
    const int maxW = q.w * s_density, maxH = q.h * s_density;
    const float r = q.r * s_density;
    float sx = 0, sy = 0, sw = w, sh = h;
    if (q.cover) {
        const float k = std::fmin((float)w / maxW, (float)h / maxH);
        sw = maxW * k;
        sh = maxH * k;
        sx = (w - sw) / 2;
        sy = (h - sh) / 2;
        out.w = maxW;
        out.h = maxH;
    } else {
        const float k = std::fmin(MAX_ZOOM, std::fmin((float)maxW / w, (float)maxH / h));  // jamais agrandie sur 3DS
        out.w = std::max(1, (int)(w * k + 0.5f));
        out.h = std::max(1, (int)(h * k + 0.5f));
    }
    out.density = s_density;
    out.px.assign((size_t)out.w * out.h, 0);
    // Moyenne des pixels couverts, en nombres entiers : nette, et rapide sur le processeur de la 3DS.
    const Axis X(sx, sw / out.w, out.w, w), Y(sy, sh / out.h, out.h, h);
    for (int y = 0; y < out.h; y++) {
        uint32_t* line = &out.px[(size_t)y * out.w];
        const unsigned short* wy = &Y.weight[y * Y.span];
        for (int x = 0; x < out.w; x++) {
            const unsigned short* wx = &X.weight[x * X.span];
            unsigned c0 = 0, c1 = 0, c2 = 0, al = 0, area = 0;
            for (int j = 0; j < Y.span; j++) {
                if (!wy[j]) continue;
                const stbi_uc* t = s + ((size_t)(Y.from[y] + j) * w + X.from[x]) * comp;
                for (int i = 0; i < X.span; i++, t += comp) {
                    if (!wx[i]) continue;
                    unsigned k = (unsigned)wx[i] * wy[j] >> 8;
                    area += k;
                    if (comp == 4) k = k * t[3] / 255;
                    al += k;
                    c0 += t[0] * k;
                    c1 += t[1] * k;
                    c2 += t[2] * k;
                }
            }
            if (!al) continue;
            line[x] = c0 / al | c1 / al << 8 | c2 / al << 16 | (uint32_t)(al * 255 / area) << 24;
        }
    }
    stbi_image_free(s);
    if (r > 0)  // coins arrondis : seulement les pixels des quatre coins
        for (int y = 0; y < out.h; y++) {
            const float dy = std::fmax(std::fmax(r - y - 0.5f, y + 0.5f - out.h + r), 0);
            if (dy <= 0) continue;
            for (int x = 0; x < out.w; x++) {
                const float dx = std::fmax(std::fmax(r - x - 0.5f, x + 0.5f - out.w + r), 0);
                if (dx <= 0) continue;
                const float e = std::fmin(1, std::fmax(0, r - std::sqrt(dx * dx + dy * dy) + 0.5f));
                uint32_t& v = out.px[(size_t)y * out.w + x];
                v = (v & 0xFFFFFF) | (uint32_t)((v >> 24) * e + 0.5f) << 24;
            }
        }
    return true;
}

static std::string readFile(const std::string& path)
{
    std::string d;
    if (FILE* f = fopen(path.c_str(), "rb")) {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n > 0 && (size_t)n < MAX_FILE) {
            d.resize(n);
            d.resize(fread(&d[0], 1, n, f));
        }
        fclose(f);
    }
    return d;
}

static Shared cached(const std::string& key)  // sous s_mutex
{
    for (auto it = s_cache.begin(); it != s_cache.end(); ++it)
        if (it->first == key) {
            s_cache.splice(s_cache.begin(), s_cache, it);
            return it->second;
        }
    return nullptr;
}

static void work(void*)
{
    void* client = net::newClient();
    while (!s_quit) {
        Task t;
        bool have = false;
        {
            Guard g;
            for (size_t i = 0; i < s_todo.size() && !have; i++) {
                if (s_todo[i].slot >= 0 && s_ticket[s_todo[i].slot] != s_todo[i].ticket) {  // remplacée entre-temps
                    s_todo.erase(s_todo.begin() + i--);
                    continue;
                }
                bool same = false;  // déjà en cours dans l'autre thread : elle sera bientôt en mémoire
                for (auto& k : s_working) same = same || k == s_todo[i].key;
                if (same) continue;
                t = s_todo[i];
                s_todo.erase(s_todo.begin() + i);
                have = true;
            }
            if (have) {
                if (Shared p = cached(t.key)) {
                    if (t.slot >= 0) s_ready.push_back({t.slot, p});
                    continue;
                }
                s_working.push_back(t.key);
            }
        }
        if (!have) {
            platform::sleepMs(15);
            continue;
        }
        const long long t0 = platform::nowMs();
        std::string data = t.src.data, why;
        if (data.empty() && t.src.url.compare(0, 4, "http") == 0) {
            net::Request q;
            q.url = t.src.url;
            q.timeoutS = 15;
            q.media = true;
            q.headers = {"User-Agent: ALXamz/1.0 (Nintendo 3DS homebrew)"};  // Wikimedia refuse les requêtes anonymes
            net::Response a = net::send(q, client);
            if (a.ok()) data.swap(a.body);
            else {
                const size_t h = t.src.url.find("//") + 2;
                why = t.src.url.substr(h, t.src.url.find('/', h) - h) + ", " + (a.status ? "HTTP " + std::to_string(a.status) : a.error);
            }
        } else if (data.empty())
            data = readFile(t.src.url);
        const long long t1 = platform::nowMs();
        Shared p = std::make_shared<Picture>();
        const bool ok = !data.empty() && decode(data, t.src, *p);
        LOG("image: recue en %lld ms, preparee en %lld ms", t1 - t0, platform::nowMs() - t1);
        Guard g;
        for (size_t i = 0; i < s_working.size(); i++)
            if (s_working[i] == t.key) {
                s_working.erase(s_working.begin() + i);
                break;
            }
        if (!ok) {
            s_bad++;
            s_why = !why.empty() ? why : data.empty() ? "fichier vide" : "format inconnu";
            LOG("image: echec, %s", s_why.c_str());
            continue;
        }
        s_good++;
        s_cache.push_front({t.key, p});
        s_cacheBytes += p->px.size() * 4;
        while (s_cacheBytes > s_cacheMax && s_cache.size() > 1) {
            s_cacheBytes -= s_cache.back().second->px.size() * 4;
            s_cache.pop_back();
        }
        if (t.slot >= 0 && s_ticket[t.slot] == t.ticket) s_ready.push_back({t.slot, p});
    }
    net::freeClient(client);
}

void start(int workers, size_t cacheBytes, int density)
{
    s_cacheMax = cacheBytes;
    s_density = density;
    for (int i = 0; i < workers; i++)
        if (auto* t = platform::startThread(work, 96 * 1024, platform::Background)) s_threads.push_back(t);
}
void stop()
{
    s_quit = true;
    for (auto* t : s_threads) platform::joinThread(t);
    s_threads.clear();
}

static std::string keyOf(const Source& s)
{
    // Pour une image déjà chargée : sa taille et un échantillon suffisent à la reconnaître.
    std::string k = s.url;
    if (!s.data.empty()) k = std::to_string(s.data.size()) + s.data.substr(s.data.size() / 2, 64);
    return k + "|" + std::to_string(s.w) + "x" + std::to_string(s.h) + "r" + std::to_string(s.r) + (s.cover ? "c" : "");
}

std::string report()
{
    Guard g;
    return std::to_string(s_good) + " ok, " + std::to_string(s_bad) + " ko" + (s_why.empty() ? "" : " (" + s_why + ")");
}

void fetch(int slot, const Source& s)
{
    Guard g;
    const int ticket = ++s_ticket[slot];
    for (size_t i = s_ready.size(); i-- > 0;)
        if (s_ready[i].first == slot) s_ready.erase(s_ready.begin() + i);
    if (s.url.empty() && s.data.empty()) return;
    const std::string key = keyOf(s);
    if (Shared p = cached(key)) s_ready.push_back({slot, p});
    else s_todo.push_front({slot, ticket, s, key});  // la dernière demandée d'abord
}
void prefetch(const Source& s)
{
    if (s.url.empty()) return;
    Guard g;
    const std::string key = keyOf(s);
    if (!cached(key) && s_todo.size() < 12) s_todo.push_back({-1, 0, s, key});
}
bool poll(int& slot, Picture& out)
{
    Guard g;
    if (s_ready.empty()) return false;
    slot = s_ready.front().first;
    out = *s_ready.front().second;
    s_ready.pop_front();
    return true;
}
} // namespace images
