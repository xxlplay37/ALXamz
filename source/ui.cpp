#include "ui.h"
#include "gfx.h"
#include "lang.h"
#include "qrcodegen.h"
#include <cmath>
#include <deque>
#include <map>
#include <unordered_map>
using namespace gfx;

namespace ui {
constexpr int TAB_Y = 194;
enum Ico {
    I_ADD = 0xe145, I_ALARM = 0xe855, I_CHAT = 0xe0b7, I_CHECK = 0xe5ca, I_RIGHT = 0xe5cc, I_LEFT = 0xe5cb, I_CLOSE = 0xe5cd, I_CLOUD = 0xe2bd,
    I_WAVES = 0xe1b8, I_HOME = 0xe88a, I_KEYS = 0xe312, I_MIC = 0xe029, I_NOTE = 0xe405, I_PAUSE = 0xe034, I_PLAY = 0xe037, I_RADIO = 0xe03e,
    I_REFRESH = 0xe5d5, I_MINUS = 0xe15b, I_GEAR = 0xe8b8, I_NEXT = 0xe044, I_PREV = 0xe045, I_SPEAKER = 0xe32d, I_STOP = 0xe047, I_TIMER = 0xe425,
    I_SUN = 0xe430, I_FOLDER = 0xe2c7, I_HOUSE = 0xea44, I_APPS = 0xe5c3, I_LIST = 0xe6b1, I_ROUTINE = 0xea0b, I_SKILL = 0xe87b, I_NEWS = 0xeb81, I_CAL = 0xe878, I_NOTES = 0xf1fc, I_CHEF = 0xe56c, I_STAR = 0xe838, I_STAR_OFF = 0xe83a, I_VOLUME = 0xe050, I_CART = 0xe8cc, I_TRASH = 0xe872, I_BOX = 0xe835, I_BOXED = 0xe834, I_BACK10 = 0xe059, I_FWD10 = 0xe056
};

static float s_fx = 0;           // animation de la voix : présence, de 0 à 1
static float s_glass = 0;
static int s_accent = 0, s_voice = 0;
static bool s_day = false;
static int s_backdrop = 0, s_frame = 0;
static struct Theme { Color bg, bg2, card, card2, text, sub, accent, onAccent, soft; } T;
static const Color ACCENTS[] = {rgb(0x2F, 0xC4, 0xEA), rgb(0x8B, 0x7C, 0xFF), rgb(0xFF, 0x7A, 0x9A), rgb(0x45, 0xD0, 0x8A), rgb(0xFF, 0xAE, 0x3D)};
static const Color RED = rgb(0xF0, 0x55, 0x55), GREEN = rgb(0x45, 0xD0, 0x8A), WHITE = rgb(255, 255, 255);

static void theme(const Prefs& p)
{
    Color a = ACCENTS[p.accent % 5];
    if (p.light) T = {rgb(0xF4, 0xF6, 0xFA), rgb(0xE4, 0xEA, 0xF3), WHITE, rgb(0xDD, 0xE4, 0xEE), rgb(0x1A, 0x22, 0x30), rgb(0x5C, 0x68, 0x7C), mix(a, rgb(0, 0, 0), 0.2f), WHITE, 0};
    else T = {rgb(0x10, 0x14, 0x1E), rgb(0x1A, 0x20, 0x30), rgb(0x23, 0x2B, 0x3D), rgb(0x37, 0x42, 0x5A), rgb(0xF2, 0xF5, 0xFA), rgb(0xA4, 0xB0, 0xC4), a, rgb(0x08, 0x18, 0x22), 0};
    T.soft = mix(T.card, T.accent, 0.26f);
    s_glass = p.glass / 100.0f;
    s_backdrop = p.backdrop;
    s_accent = p.accent % 5;
    s_day = p.light;
    s_voice = p.voice;
    if (p.glass < 3) return;
    // Effet verre : les cartes deviennent des plaques claires, le fond coloré se voit à travers.
    T.card = alpha(WHITE, p.light ? 150 : 34);
    T.card2 = alpha(p.light ? rgb(0x1C, 0x34, 0x5E) : WHITE, p.light ? 34 : 54);
    T.soft = alpha(T.accent, 110);
}
// Rectangle arrondi. Les cartes sont en verre : plus le réglage est fort, moins il reste de teinte derrière.
static void slab(float x, float y, float w, float h, float r, Color c)
{
    if (s_glass < 0.03f || h < 16 || (c != T.card && c != T.soft)) return gfx::round(x, y, w, h, r, c);
    const float g = s_glass;
    if (g < 0.97f) gfx::round(x, y, w, h, r, alpha(s_day ? WHITE : rgb(0x1E, 0x26, 0x3A), (int)((s_day ? 170 : 205) * (1 - g))));
    if (c == T.soft) glass(x, y, w, h, r, alpha(T.accent, 150), alpha(T.accent, 82), alpha(WHITE, 130), alpha(WHITE, 46));
    else if (s_day) glass(x, y, w, h, r, alpha(WHITE, 165), alpha(WHITE, 88), alpha(WHITE, 240), alpha(WHITE, 130));
    else glass(x, y, w, h, r, alpha(WHITE, 50), alpha(WHITE, 16), alpha(WHITE, 112), alpha(WHITE, 34));
}

// ---------------------------------------------------------------- Fond et animation de la voix
static bool s_top = true;        // écran en cours de dessin
static float s_amp = 0;  // animation : présence (0 à 1) et niveau, lissés
static int s_demo = -1000;       // aperçu, quand on change le réglage
static Color s_wheel[5];
static Color wheel(float u)      // dégradé en boucle
{
    u = (u - std::floor(u)) * 5;
    const int i = (int)u % 5;
    return mix(s_wheel[i], s_wheel[(i + 1) % 5], u - std::floor(u));
}
static Color field(float x, float y)
{
    const Color base = s_top ? mix(T.bg, T.bg2, y / 240) : T.bg;
    if (s_backdrop == 2) return base;
    const float w = s_top ? 400 : 320, t = s_frame * 0.009f, k = s_glass < 0.03f ? (s_backdrop == 1 ? 0.48f : 0.26f) : s_backdrop == 1 ? 0.52f + 0.22f * s_glass : 0.30f + 0.24f * s_glass;
    const struct { float x, y, r; Color c; float k; } B[3] = {{w * (0.24f + 0.10f * std::sin(t)), 24 + 14 * std::cos(t * 1.3f), 135, s_wheel[0], 1},
        {w * (0.86f + 0.08f * std::sin(t * 0.8f + 2)), 128 + 26 * std::sin(t * 0.9f), 120, s_wheel[1], 0.85f}, {w * (0.14f + 0.10f * std::cos(t * 0.7f)), 236, 105, s_wheel[2], s_backdrop == 1 ? 0.75f : 0.45f}};
    Color c = base;
    for (auto& b : B) {
        const float dx = (x - b.x) / b.r, dy = (y - b.y) / b.r, q = 1 / (1 + dx * dx + dy * dy);
        c = mix(c, b.c, q * q * q * k * b.k);
    }
    return c | 0xFF000000;
}
// Fond entre deux hauteurs. Les mêmes lignes servent à masquer ce qui défile sous un titre : le raccord est invisible.
static float s_eye = 0;  // relief : le contenu flotte devant le fond, décalé en sens inverse pour chaque œil
static float s_sx = 0, s_sy = 0;  // décalage en cours, pendant une animation de page
static void slide(float x, float y)
{
    s_sx = x;
    s_sy = y;
    shift(x + s_eye, y);
}
static void band(float from, float to);
static void backdrop(float from, float to)
{
    if (s_sx || s_sy || s_eye) shift(0, 0);  // le fond, lui, ne bouge pas
    band(from, to);
    if (s_sx || s_sy || s_eye) shift(s_sx + s_eye, s_sy);
}
static void band(float from, float to)
{
    static const float TOP[] = {0, 26, 62, 98, 134, 170, 206, 240}, LOW[] = {0, 37, 40, 78, 116, 154, 193, 240};
    const float* Y = s_top ? TOP : LOW;
    const int cols = s_top ? 10 : 8;
    if (s_backdrop == 2) return grad(0, from, cols * 40, to - from, field(0, from), field(0, to));
    for (int j = 0; j < 7; j++) {
        if (Y[j] < from || Y[j + 1] > to) continue;
        Color a = field(0, Y[j]), b = field(0, Y[j + 1]);
        for (int i = 0; i < cols; i++) {
            const Color c = field((i + 1) * 40, Y[j]), d = field((i + 1) * 40, Y[j + 1]);
            mesh(i * 40, Y[j], 40, Y[j + 1] - Y[j], a, c, b, d);
            a = c;
            b = d;
        }
    }
}
static void feel(const View& v)  // suit la voix en douceur
{
    static int last = -1;
    if (last >= 0 && last != v.prefs.voice) s_demo = s_frame;
    last = v.prefs.voice;
    const Color a = ACCENTS[v.prefs.accent % 5];
    s_wheel[0] = a;
    s_wheel[1] = mix(a, rgb(0x6A, 0x5C, 0xFF), 0.75f);
    s_wheel[2] = rgb(0xC0, 0x5C, 0xFF);
    s_wheel[3] = rgb(0xFF, 0x5F, 0xA2);
    s_wheel[4] = rgb(0x4F, 0xE3, 0xFF);
    const bool demo = s_frame - s_demo < 200, on = v.recording || v.speaking || (v.busy && v.linked && !v.linking) || demo;
    s_fx += ((on ? 1 : 0) - s_fx) * 0.10f;
    if (!on && s_fx < 0.01f) s_fx = 0;
    const float t = s_frame / 60.0f, talk = 0.42f + 0.3f * std::sin(t * 6.1f) * std::sin(t * 2.3f) + 0.16f * std::sin(t * 11.7f);
    const float want = v.recording ? std::fmin(1, 0.12f + v.level * 2.6f) : v.speaking || demo ? talk : 0.16f;
    s_amp += (want - s_amp) * (want > s_amp ? 0.28f : 0.12f);
}
// Onde lumineuse : un ruban clair, une seconde ligne plus foncée, des fils très fins et quelques particules.
// La même quand on parle et quand Alexa répond.
static void wave(float cy)
{
    if (s_fx <= 0) return;
    grad(-8, cy - 44, 416, 240 - cy + 44, alpha(T.bg, 0), alpha(T.bg, (int)(215 * s_fx)));
    const float t = s_frame / 60.0f, A = (3 + 25 * s_amp) * s_fx;
    const Color a = ACCENTS[s_accent], deep = mix(a, rgb(0x18, 0x22, 0xF0), 0.6f), core = s_day ? a : mix(a, WHITE, 0.6f);
    static const float K[4][6] = {{7.0f, 2.6f, 0, 12.4f, -1.7f, 1}, {5.6f, -2.1f, 1.4f, 10.2f, 1.5f, 0}, {8.6f, 1.9f, 2.2f, 14.5f, -2.3f, 0}, {6.4f, -1.5f, 3.6f, 11.6f, 2.0f, 2}};
    auto y = [&](int k, float env, float u) { return cy + A * (k > 1 ? 1.25f : 1) * env * (0.62f * std::sin(u * K[k][0] + t * K[k][1] + K[k][2]) + 0.38f * std::sin(u * K[k][3] + t * K[k][4] + K[k][5])); };
    for (int k = 3; k >= 0; k--) {
        float e0 = 0, y0 = y(k, 0, 0);
        for (int i = 1; i <= 36; i++) {
            const float u = i / 36.0f, e = std::sin(u * 3.1416f), y1 = y(k, e, u), x0 = 20 + (i - 1) * 10, x1 = x0 + 10, p = std::fmin(1, (e + e0) * 0.9f) * s_fx;
            if (k > 1) strip(x0, y0, x1, y1, 1.2f, alpha(a, (int)(95 * p)), alpha(a, 0));
            else {
                strip(x0, y0, x1, y1, k ? 7 : 14, alpha(k ? deep : a, (int)((k ? 80 : 100) * p)), alpha(k ? deep : a, 0));
                strip(x0, y0, x1, y1, (k ? 2.4f : 4.2f) * (0.4f + 0.6f * p), alpha(k ? deep : core, (int)(255 * p)), alpha(k ? deep : a, (int)(110 * p)));
            }
            e0 = e;
            y0 = y1;
        }
    }
    for (int i = 0; i < 14; i++) {
        const float q = std::sin(i * 12.99f) * 43758.5f, z = q - std::floor(q), life = t * (0.10f + 0.12f * z) + i * 0.37f, l = life - std::floor(life);
        haze(50 + 300 * std::fmod(z * 7.3f + i * 0.13f, 1.0f), cy - 4 - l * 34 - 8 * z, 1.6f + 1.8f * z, alpha(core, (int)(230 * std::sin(l * 3.1416f) * s_fx * (0.35f + 0.65f * s_amp))));
    }
}
static void orb(float cx, float cy)  // lueurs qui tournent autour du micro
{
    const float t = s_frame / 60.0f;
    haze(cx, cy, 64 + 14 * s_amp, alpha(s_wheel[1], (int)(150 * s_fx)));
    glow(cx, cy, 36 + 5 * s_amp, alpha(mix(s_wheel[1], s_wheel[2], 0.5f + 0.5f * std::sin(t * 0.9f)), (int)(255 * s_fx)));
    for (int i = 0; i < 5; i++) {
        const float a = t * (1.2f + 0.3f * i) * (i & 1 ? -1 : 1) + i * 1.257f, d = (13 + 9 * s_amp) * s_fx;
        haze(cx + std::cos(a) * d, cy + std::sin(a) * d, 30 + 6 * s_amp, alpha(s_wheel[i], (int)(235 * s_fx)));
    }
    haze(cx - 11, cy - 15, 17, alpha(WHITE, (int)(170 * s_fx)));
}

struct Rect {
    float x, y, w, h;
    bool in(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

static int s_lastMsg = -100000;
static Page s_page = Home;

// ---------------------------------------------------------------- Texte
// Traduction au moment d'afficher. s_raw : contenu (noms, notes, paroles, réponses), jamais traduit.
static bool s_raw = false;
struct Raw {
    bool was = s_raw;
    Raw(bool on = true) { s_raw = s_raw || on; }
    ~Raw() { s_raw = was; }
};
static std::unordered_map<std::string, std::string> s_said;
static const std::string& L(const std::string& s)
{
    if (s_raw || !lang::current()) return s;
    bool letters = false;
    for (unsigned char c : s) letters = letters || (c >= 'A' && c <= 'z') || c >= 0xC3;
    if (!letters) return s;  // heure, nombre
    auto it = s_said.find(s);
    if (it != s_said.end()) return it->second;
    if (s_said.size() > 400) s_said.clear();
    return s_said[s] = lang::tr(s);
}
static void txt(const std::string& s, float x, float y, Font f, Color c, Align a = Left) { gfx::text(L(s), x, y, f, c, a); }
static float wid(const std::string& s, Font f) { return gfx::width(L(s), f); }

static std::string cut(std::string s)  // retire le dernier caractère UTF-8
{
    while (!s.empty() && (s.back() & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
    return s;
}
static std::string fit(const std::string& fr, float w, Font f)
{
    const std::string in = L(fr);
    Raw raw;
    if (wid(in, f) <= w) return in;
    static std::map<std::string, std::string> cache;  // clé : texte, largeur et police
    std::string key = in + "\n" + std::to_string((int)w) + "/" + std::to_string(f);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    std::string s = in;
    while (!s.empty() && wid(s + "...", f) > w) s = cut(s);
    if (cache.size() > 200) cache.clear();
    return cache[key] = s + "...";
}
static std::vector<std::string> wrapNow(const std::string& s, float maxW, Font f)
{
    std::vector<std::string> out;
    std::string line, word;
    auto flush = [&]() {
        if (word.empty()) return;
        std::string cand = line.empty() ? word : line + " " + word;
        if (wid(cand, f) > maxW && !line.empty()) {
            out.push_back(line);
            cand = word;
        }
        while (wid(cand, f) > maxW) {
            std::string a = cand;
            while (a.size() > 4 && wid(a, f) > maxW) a = cut(a);
            out.push_back(a);
            cand.erase(0, a.size());
        }
        line = cand;
        word.clear();
    };
    for (char c : s) {
        if (c != ' ' && c != '\n') {
            word += c;
            continue;
        }
        flush();
        if (c == '\n') {
            out.push_back(line);
            line.clear();
        }
    }
    flush();
    if (!line.empty()) out.push_back(line);
    return out;
}
static std::string clockText(long long ms, bool up = false)
{
    long long s = ms > 0 ? (ms + (up ? 0 : 999)) / 1000 : 0;
    char b[32];
    if (s >= 3600) snprintf(b, sizeof(b), "%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
    else snprintf(b, sizeof(b), "%lld:%02lld", s / 60, s % 60);
    return b;
}

static std::vector<std::string> wrap(const std::string& fr, float maxW, Font f)
{
    const std::string s = L(fr);
    Raw raw;
    struct Old { std::string s; float w; Font f; std::vector<std::string> out; };
    static std::deque<Old> cache;  // un texte affiché n'est découpé qu'une fois
    for (auto& o : cache)
        if (o.w == maxW && o.f == f && o.s == s) return o.out;
    if (cache.size() >= 48) cache.pop_front();
    cache.push_back({s, maxW, f, wrapNow(s, maxW, f)});
    return cache.back().out;
}

// ---------------------------------------------------------------- Conversation
struct Laid {
    Bubble::Who who;
    std::vector<std::string> lines;
    float w = 0, born = 0;
    std::string text = {};
};
static bool s_big = false;  // grands caractères
static Font chatFont() { return s_big ? Title : Body; }
static float chatLine() { return s_big ? 25 : 18; }
static std::deque<Laid> s_log;
static float s_tabW[5] = {104, 50, 50, 50, 50};  // largeur animée des onglets
static float s_chat = 0, s_height = 0, s_cardScroll = 0, s_cardMax = 0;
static bool s_cardOn = false;

static float bubbleH(const Laid& l) { return l.lines.size() * chatLine() + (l.who == Bubble::Info ? 4 : 12); }

constexpr const char* VOICE = "(message vocal)";
static Laid lay(Bubble::Who who, const std::string& text)
{
    Laid l;
    l.who = who;
    Raw raw(who != Bubble::Info && text != VOICE);
    l.lines = wrap(text.size() > 700 ? text.substr(0, text.find(' ', 690)) + " ..." : text, 272, chatFont());
    for (auto& s : l.lines) l.w = std::fmax(l.w, wid(s, chatFont()));
    l.text = text;
    l.born = s_frame;
    return l;
}
static void measure()
{
    s_height = 0;
    for (auto& x : s_log) s_height += bubbleH(x) + 8;
}
void heard(const std::string& text)
{
    for (size_t i = s_log.size(); i-- > 0;)
        if (s_log[i].who == Bubble::Me) {
            if (s_log[i].lines.size() == 1 && s_log[i].lines[0] == VOICE) s_log[i] = lay(Bubble::Me, text);
            break;
        }
    measure();
}

void add(Bubble::Who who, const std::string& text)
{
    Laid l = lay(who, text);
    if (l.lines.empty()) return;
    s_log.push_back(l);
    if (s_log.size() > 40) s_log.pop_front();
    measure();
    s_chat = 0;
    s_lastMsg = s_frame;
}

void scrollTop(float dy)
{
    if (s_cardOn) {
        s_cardScroll = std::fmin(std::fmax(s_cardScroll - dy, 0), s_cardMax);
        return;
    }
    s_chat = std::fmin(std::fmax(s_chat + dy, 0), std::fmax(0, s_height - 196));
    s_lastMsg = s_frame;
}
void languageChanged()
{
    s_said.clear();
    for (auto& t : s_tabW) t = 50;
}
void cardShown() { s_cardScroll = 0; }
void setPage(Page p) { s_page = p; }
const Swatch COLORS[8] = {{"red", 0xE53935}, {"orange", 0xFB8C00}, {"yellow", 0xFDD835}, {"green", 0x43A047}, {"cyan", 0x26C6DA}, {"blue", 0x1E63E9}, {"purple", 0x8E24AA}, {"pink", 0xF48FB1}};
const Swatch WHITES[5] = {{"warm_white", 0xFFC070}, {"soft_white", 0xFFD9A8}, {"white", 0xFFF1E0}, {"daylight_white", 0xF3F6FF}, {"cool_white", 0xD6E4FF}};
static int tabOf(Page p) { return p == HomePage ? House : p > More ? More : p; }
static Page parent(Page p) { return p == HomePage ? House : p == Devices ? SettingsPage : p == Items ? Lists : p == SkillPage ? Skills : p == RecipePage ? Recipes : More; }
static bool isList(Page p) { return p == House || (p >= Lists && p < RecipePage); }
Page page() { return s_page; }
bool back()
{
    if (s_page <= More) return false;
    s_page = parent(s_page);
    return true;
}
void nextTab(int d) { s_page = (Page)((tabOf(s_page) + 5 + d) % 5); }

// ---------------------------------------------------------------- Petits éléments
static void toggle(float x, float y, bool on)
{
    slab(x, y, 40, 22, 11, on ? T.accent : T.card2);
    disc(x + (on ? 29 : 11), y + 11, 8, on ? T.onAccent : T.sub);
}
static void alertCard(const AlertRow& a, float x, float y, float w, float h, bool cross)
{
    bool late = a.leftMs <= 0;
    slab(x, y, w, h, 14, late ? RED : T.card);
    float p = a.totalMs > 0 ? std::fmin(1, std::fmax(0, (float)a.leftMs / a.totalMs)) : 0;
    float cy = y + h / 2, cx = x + h / 2;
    disc(cx, cy, h / 2 - 7, late ? mix(RED, WHITE, 0.25f) : T.card2);
    arc(cx, cy, h / 2 - 7, 3, p, T.accent);
    icon(a.label == "Minuteur" ? I_TIMER : I_ALARM, cx, cy, 20, late ? WHITE : T.text);
    txt(fit(a.label, w - h - (cross ? 26 : 8), Small), x + h, cy - 19, Small, late ? WHITE : T.sub);
    txt(clockText(a.leftMs), x + h, cy - 7, Title, late ? WHITE : T.text);
    if (cross) icon(I_CLOSE, x + w - 16, cy, 20, late ? WHITE : T.sub);
}

// ---------------------------------------------------------------- Écran du haut
static void drawClock(const View& v)
{
    static const char* TIPS[] = {"« Alexa, quel temps fait-il ? »", "« Alexa, mets un minuteur de 5 minutes »", "« Alexa, raconte-moi une blague »", "« Alexa, mets de la musique »", "« Alexa, quelle heure est-il à Tokyo ? »"};
    bool al = !v.alerts.empty();
    const bool busy = !al && (!v.notes.empty() || !v.nextEvent.empty());
    txt(v.clock, 200, al ? 6 : busy ? 8 : 26, Clock, T.text, Center);
    txt(v.date, 200, al ? 92 : busy ? 95 : 116, Title, T.sub, Center);
    if (busy && !v.nextEvent.empty()) {
        std::string e = fit(v.nextEvent, 330, Body);
        float w = wid(e, Body) + 26;
        icon(I_CAL, 200 - w / 2 + 8, 133, 20, T.accent);
        txt(e, 200 - w / 2 + 24, 124, Body, T.text);
    }
    if (busy) {
        size_t n = std::fmin(v.notes.size(), 2);
        float w = n == 2 ? 178 : 260, x = 200 - (n * (w + 8) - 8) / 2;
        for (size_t i = 0; i < n; i++, x += w + 8) {
            slab(x, 150, w, 36, 8, rgb(0xFF, 0xE0, 0x82));
            txt(fit(v.notes[i], w - 20, Body), x + 10, 159, Body, rgb(0x3A, 0x2F, 0x08));
        }
    }
    if (al) {
        size_t n = std::fmin(v.alerts.size(), 3);
        float w = n == 3 ? 124 : 140, x = 200 - (n * (w + 8) - 8) / 2;
        for (size_t i = 0; i < n; i++, x += w + 8) alertCard(v.alerts[i], x, 126, w, 50, false);
    }
    std::string tip = !v.linked ? "Relie ton compte Amazon dans Réglages" : v.prefs.wake ? TIPS[s_frame / 480 % 5] : "Appuie sur le micro pour parler";
    if (s_fx > 0.2f && s_voice == 0) return;  // l'onde prend la place
    float w = wid(tip, Body) + 30;
    slab(200 - w / 2, 192, w, 30, 15, T.card);
    txt(tip, 200, 198, Body, T.accent, Center);
}

static void topBar(const View& v, const std::string& right)
{
    backdrop(0, 26);
    txt(v.clock, 12, 5, Body, T.text);
    std::string r = right;
    if (!v.alerts.empty()) r = v.alerts[0].label + " " + clockText(v.alerts[0].leftMs);
    txt(fit(r, 290, Small), 388, 6, Small, T.sub, Right);
}

static void drawChat(const View& v)
{
    float y = s_height < 196 ? 34 : 230 - s_height + s_chat;
    if (s_voice == 0) y -= std::floor(std::fmin(64, std::fmax(0, y + s_height - 172)) * s_fx);  // laisse la place à l'onde
    for (auto& l : s_log) {
        float h = bubbleH(l);
        if (y + h > 24 && y < 240) {
            float in = std::fmin(1, (s_frame - l.born) / 10.0f), up = std::floor((1 - in) * (1 - in) * 14);
            float w = l.w + 24, x = l.who == Bubble::Me ? 390 - w : l.who == Bubble::Info ? 200 - w / 2 : 38;
            if (l.who == Bubble::Alexa) {
                disc(22, y + 15 + up, 11, T.accent);
                disc(22, y + 15 + up, 8, T.bg);
            }
            if (l.who != Bubble::Info) slab(x, y + up, w, h, 14, l.who == Bubble::Me ? T.accent : T.card);
            for (size_t i = 0; i < l.lines.size(); i++) {
                if (l.who == Bubble::Info) gfx::text(l.lines[i], 200, y + 2 + i * chatLine() + up, chatFont(), T.sub, Center);
                else gfx::text(l.lines[i], x + 12, y + 6 + i * chatLine() + up, chatFont(), l.who == Bubble::Me ? T.onAccent : T.text);
            }
        }
        y += h + 8;
    }
    topBar(v, v.status);
}

static void drawLyrics(const View& v)
{
    topBar(v, v.artist.empty() ? v.song : v.song + " - " + v.artist);
    s_cardMax = 0;
    if (!v.lyrics || v.lyrics->empty()) {
        txt(v.lyricsBusy ? "Recherche des paroles..." : "Pas de paroles pour ce morceau.", 200, 110, Body, T.sub, Center);
        return;
    }
    const auto& l = *v.lyrics;
    Raw raw;
    if (l[0].ms < 0 || v.lenMs <= 0) {  // pas synchronisées, ou radio : on ne sait pas où en est la chanson
        float y = 36 - s_cardScroll;
        for (auto& x : l)
            for (auto& w : wrap(x.text.empty() ? " " : x.text, 360, Body)) {
                if (y > 10 && y < 240) txt(w, 200, y, Body, T.text, Center);
                y += 20;
            }
        s_cardMax = std::fmax(0, y + s_cardScroll - 236);
        backdrop(0, 26);
        topBar(v, v.song);
        return;
    }
    int now = -1;
    while (now + 1 < (int)l.size() && l[now + 1].ms <= v.posMs + 250) now++;
    auto put = [&](int i, float y, bool draw) {  // hauteur de la ligne
        auto w = wrap(l[i].text.empty() ? "..." : l[i].text, 370, i == now ? Title : Body);
        const float h = i == now ? 26 : 20;
        for (size_t k = 0; draw && k < w.size(); k++)
            if (y + k * h > 24 && y + k * h < 236) txt(w[k], 200, y + k * h, i == now ? Title : Body, i == now ? T.accent : i < now ? alpha(T.sub, 110) : T.sub, Center);
        return w.size() * h + 6;
    };
    const int mid = now < 0 ? 0 : now;
    float y = 112, up = 112;
    for (int i = mid; i < (int)l.size() && y < 236; i++) y += put(i, y, true);
    for (int i = mid - 1; i >= 0 && up > 26; i--) {
        up -= put(i, 0, false);
        put(i, up, true);
    }
    backdrop(0, 26);
    topBar(v, v.artist.empty() ? v.song : v.song + " - " + v.artist);
}

static void drawMusicTop(const View& v)
{
    if (v.lyricsOn) return drawLyrics(v);
    slab(20, 48, 150, 150, 16, T.card);
    if (v.pic[6]) image(v.pic[6], 95, 123);
    else {
        glow(95, 123, 48 + (v.music == 2 ? 5 * std::sin(s_frame * 0.06f) : 0), T.soft);
        icon(I_NOTE, 95, 123, 72, T.accent);
    }
    auto lines = wrap(v.song, 200, Title);
    if (lines.size() > 3) {
        lines.resize(3);
        lines[2] = fit(lines[2] + " ...", 200, Title);
    }
    float h = lines.size() * 25 + 24, y = 112 - h / 2;
    for (auto& l : lines) {
        txt(l, 186, y, Title, T.text);
        y += 25;
    }
    txt(fit(v.artist, 200, Body), 186, y + 2, Body, T.sub);
    slab(186, 172, 196, 6, 3, T.card2);
    if (v.lenMs > 0) {
        float p = std::fmin(1, (float)v.posMs / v.lenMs);
        slab(186, 172, std::fmax(6, 196 * p), 6, 3, T.accent);
        txt(clockText(v.posMs, true), 186, 182, Small, T.sub);
        txt(clockText(v.lenMs, true), 382, 182, Small, T.sub, Right);
    } else {
        float x = v.music == 2 ? 78 + 78 * std::sin(s_frame * 0.03f) : 78;
        slab(186 + x, 172, 40, 6, 3, T.accent);
        txt(v.music == 1 ? "Chargement..." : v.music == 3 ? "En pause" : clockText(v.posMs, true), 186, 182, Small, T.sub);
    }
    topBar(v, v.status);
}

static int weatherIcon(const std::string& s)
{
    for (const char* k : {"soleil", "Soleil", "nsoleill", "clair", "Clair", "Dégagé", "dégagé"})
        if (s.find(k) != std::string::npos) return I_SUN;
    return I_CLOUD;
}

static void drawCard(const View& v)
{
    const Card& c = *v.card;
    s_cardMax = 0;
    if (c.kind == Card::Weather) {
        txt(fit(c.title, 370, Title), 18, 32, Title, T.text);
        txt(fit(c.sub, 370, Small), 18, 55, Small, T.sub);
        if (v.pic[0]) image(v.pic[0], 60, 108);
        else icon(c.icon ? c.icon : weatherIcon(c.body), 60, 108, 72, T.accent);
        std::string now = c.now;  // la grande police n'a que les chiffres et le signe degré
        txt(now, 108, 84, Big, T.text);
        float x = 124 + wid(now, Big);
        auto lines = wrap(c.body, 384 - x, Body);
        for (size_t i = 0; i < lines.size() && i < 2; i++) txt(lines[i], x, 80 + i * 18, Body, T.text);
        if (!c.high.empty()) txt("Max " + c.high + "   Min " + c.low, x, 80 + std::fmin(lines.size(), 2) * 18 + 2, Small, T.sub);
        size_t n = c.days.size();
        float w = n ? (372 - (n - 1) * 6) / n : 0;
        for (size_t i = 0; i < n; i++) {
            float dx = 14 + i * (w + 6);
            slab(dx, 146, w, 84, 14, T.card);
            txt(fit(c.days[i].name, w - 6, Small), dx + w / 2, 151, Small, T.sub, Center);
            if (v.pic[1 + i]) image(v.pic[1 + i], dx + w / 2, 184);
            else icon(c.days[i].icon ? c.days[i].icon : I_CLOUD, dx + w / 2, 184, 36, T.accent);
            txt(c.days[i].high + "  " + c.days[i].low, dx + w / 2, 208, Small, T.text, Center);
        }
        topBar(v, "Météo");
        return;
    }
    float left = 18, w = 364, y0 = 34 - s_cardScroll, y = y0;
    if (c.kind == Card::Text && v.pic[0]) {
        float iw = imageW(v.pic[0]);
        image(v.pic[0], 18 + iw / 2, 132);
        left += iw + 14;
        w -= iw + 14;
    }
    for (auto& l : wrap(c.title, w, Title)) {
        txt(l, left, y, Title, T.text);
        y += 25;
    }
    if (!c.sub.empty()) {
        txt(fit(c.sub, w, Small), left, y, Small, T.accent);
        y += 18;
    }
    y += 4;
    if (c.kind == Card::List) {
        for (auto& r : c.rows) {
            auto lines = wrap(r.second.empty() ? r.first : r.second, w - 60, Body);
            float h = std::fmax(1, lines.size()) * 18 + 10;
            if (y + h > 20 && y < 240) {
                slab(left - 6, y, w + 12, h, 12, T.card);
                if (!r.second.empty()) txt(fit(r.first, 44, Body), left + 6, y + 5, Body, T.accent);
                for (size_t i = 0; i < lines.size(); i++) txt(lines[i], left + (r.second.empty() ? 8 : 52), y + 5 + i * 18, Body, T.text);
            }
            y += h + 6;
        }
    } else
        for (auto& l : wrap(c.body, w, Body)) {
            if (y > 10 && y < 240) txt(l, left, y, Body, T.text);
            y += 19;
        }
    s_cardMax = std::fmax(0, y - y0 - 196);
    if (s_cardMax > 0) {
        float h = 190 * 196 / (196 + s_cardMax);
        slab(392, 36 + (190 - h) * s_cardScroll / s_cardMax, 4, h, 2, T.card2);
    }
    topBar(v, v.pc ? "Échap : fermer" : "B : fermer");
}

// Recette : photo et ingrédients, puis chaque étape en grand, lisible de loin.
static void drawRecipeTop(const View& v)
{
    const Recipe& r = *v.recipe;
    s_cardMax = 0;
    Raw raw;
    float left = 18, w = 364, y0 = 34 - s_cardScroll, y = y0;
    if (!v.step) {
        if (v.pic[7]) {
            float iw = imageW(v.pic[7]);
            image(v.pic[7], 18 + iw / 2, 128);
            left += iw + 14;
            w -= iw + 14;
        }
        for (auto& l : wrap(r.title, w, Title)) {
            if (y > 10) txt(l, left, y, Title, T.text);
            y += 25;
        }
        y += 4;
        for (auto& g : r.ingredients) {
            const bool head = g.size() > 2 && g.back() == ':';
            auto lines = wrap(g, w - 16, Body);
            for (size_t i = 0; i < lines.size(); i++, y += 18)
                if (y > 10 && y < 240) {
                    if (!i && !head) disc(left + 4, y + 10, 3, T.accent);
                    txt(lines[i], left + (head ? 0 : 14), y, Body, head ? T.accent : T.text);
                }
            y += 4;
        }
        y += 14;
        gfx::text(lang::tr("Wikilivres, CC BY-SA"), left, y, Small, T.sub);
        y += 18;
    } else {
        disc(38, y + 20, 20, T.accent);
        txt(std::to_string(v.step), 38, y + 8, Title, T.onAccent, Center);
        const std::string& t = r.steps[v.step - 1];
        auto lines = wrap(t, 310, Title);  // en grand si ça tient, sinon en taille normale
        const bool big = lines.size() <= 7;
        if (!big) lines = wrap(t, 310, Body);
        for (auto& l : lines) {
            if (y > 10 && y < 240) txt(l, 72, y + (big ? 6 : 0), big ? Title : Body, T.text);
            y += big ? 27 : 20;
        }
    }
    s_cardMax = std::fmax(0, y - y0 - 196);
    if (s_cardMax > 0) {
        float h = 190 * 196 / (196 + s_cardMax);
        slab(392, 36 + (190 - h) * s_cardScroll / s_cardMax, 4, h, 2, T.card2);
    }
    topBar(v, v.step ? r.title : lang::tr(std::to_string(r.steps.size()) + " étapes"));
}

// Cadre photo : photo de la console, avec l'heure par-dessus.
static void drawPhoto(const View& v)
{
    rect(0, 0, 400, 240, rgb(0, 0, 0));
    image(v.pic[8], 200, 120);
    grad(0, 170, 400, 70, rgb(0, 0, 0, 0), rgb(0, 0, 0, 170));
    txt(v.clock, 14, 190, Big, WHITE);
    txt(v.date, 388, 210, Body, WHITE, Right);
    if (!v.alerts.empty()) alertCard(v.alerts[0], 248, 10, 142, 50, false);
    float y = 10;  // prochain rendez-vous et première note, sur la photo
    if (!v.nextEvent.empty()) {
        std::string e = fit(v.nextEvent, 190, Body);
        slab(10, y, wid(e, Body) + 24, 28, 14, rgb(0, 0, 0, 170));
        txt(e, 22, y + 5, Body, WHITE);
        y += 34;
    }
    if (!v.notes.empty()) {
        std::string e = fit(v.notes[0], 190, Body);
        slab(10, y, wid(e, Body) + 24, 28, 8, rgb(0xFF, 0xE0, 0x82));
        txt(e, 22, y + 5, Body, rgb(0x3A, 0x2F, 0x08));
    }
}

// Lueur du bas, comme l'anneau des Echo.
static void drawGlow(const View& v)
{
    if (!(v.recording || (v.busy && !v.linking) || v.speaking || v.ringing)) return;
    Color c = v.ringing ? RED : T.accent;
    float t = s_frame * 0.07f;
    for (int i = 0; i < 50; i++) {
        float p = (i + 0.5f) / 50, k;
        if (v.recording) k = 0.35f + 0.65f * std::fmin(1, v.level * 2.5f) * (1 - std::fabs(p - 0.5f) * 1.6f);
        else if (v.busy && !v.speaking) k = std::pow(0.5f + 0.5f * std::cos((p - 0.5f) * 5 - 3.0f * std::sin(t)), 4.0f);
        else k = 0.55f + 0.45f * std::sin(t * 1.3f + p * 6);
        k = std::fmin(1, std::fmax(0, k));
        grad(i * 8, 236 - 18 * k, 8, 18 * k, alpha(c, 0), alpha(c, 140));
        rect(i * 8, 236, 8, 4, mix(T.bg, c, 0.3f + 0.7f * k));
    }
}

static void drawQr(const View& v)
{
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
    static std::string made;
    static int n = 0;
    const std::string& target = v.linking ? v.link : v.qr;
    if (made != target) {
        made = target;
        n = qrcodegen_encodeText(made.c_str(), tmp, qr, qrcodegen_Ecc_LOW, 1, 10, qrcodegen_Mask_AUTO, true) ? qrcodegen_getSize(qr) : 0;
    }
    slab(14, 19, 202, 202, 18, WHITE);
    if (n) {
        int m = 202 / (n + 8);  // marge blanche de 4 modules, exigée par la norme
        float ox = std::floor(115 - n * m / 2.0f), oy = std::floor(120 - n * m / 2.0f);
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n;) {
                int e = x;
                while (e < n && qrcodegen_getModule(qr, e, y)) e++;
                if (e > x) rect(ox + x * m, oy + y * m, (e - x) * m, m, rgb(0x10, 0x14, 0x1E));
                x = e + 1;
            }
    }
    txt(v.pc && v.linking ? "Ouvre cette page" : "Scanne-moi !", 310, 40, Title, T.text, Center);
    txt("avec l'appareil photo", 310, 74, Body, T.sub, Center);
    txt(v.linking ? "de ton téléphone," : "de ton téléphone.", 310, 92, Body, T.sub, Center);
    if (!v.linking) {
        auto lines = wrap(v.qrTitle, 170, Body);
        for (size_t i = 0; i < lines.size() && i < 4; i++) txt(lines[i], 310, 136 + i * 18, Body, T.accent, Center);
        return;
    }
    txt("sur le même Wi-Fi.", 310, 110, Body, T.sub, Center);
    txt("Ou tape :", 310, v.linkCode.empty() ? 148 : 130, Small, T.sub, Center);
    if (!v.linkCode.empty()) {
        txt("Code pour le PC :", 310, 182, Small, T.sub, Center);
        txt(v.linkCode, 310, 197, Title, T.text, Center);
    }
    const float ly = v.linkCode.empty() ? 166 : 146;
    size_t s = v.link.find("//");
    std::string l = v.link.substr(s == std::string::npos ? 0 : s + 2);
    float w = wid(l, Body) + 24;
    slab(310 - w / 2, ly, w, 28, 14, T.card);
    txt(l, 310, ly + 5, Body, T.accent, Center);
}

// Choix du compte : grandes photos rondes, comme sur une console de salon.
static void avatar(const ProfileRow& p, float cx, float cy, float r, Color back)
{
    static const Color TINT[] = {rgb(0x1E, 0x88, 0xE5), rgb(0x8E, 0x5C, 0xF0), rgb(0xE9, 0x55, 0x7F), rgb(0x2E, 0xA8, 0x6B), rgb(0xE0, 0x8A, 0x1E), rgb(0x3A, 0x9C, 0xB0)};
    (void)back;
    if (p.pic && imageW(p.pic) >= r * 2 - 2) return image(p.pic, cx, cy);
    unsigned h = 0;
    for (unsigned char c : p.name) h = h * 31 + c;
    disc(cx, cy, r, TINT[h % 6]);
    std::string i = p.name.substr(0, (unsigned char)p.name[0] >= 0xC0 ? 2 : 1);
    if (i.size() == 1 && i[0] >= 'a' && i[0] <= 'z') i[0] -= 32;
    txt(i, cx, cy - 12, Title, WHITE, Center);
}
static float primeWidth(int prime) { return wid(prime == 1 ? "Prime actif" : prime == 0 ? "Sans Prime" : "Prime ?", Small) + 24; }
static void primeTag(int prime, float cx, float y)  // simple indication : pastille verte si l'abonnement est actif
{
    const float w = primeWidth(prime), x = cx - w / 2;
    slab(x, y, w, 18, 9, prime == 1 ? rgb(0x14, 0x6E, 0xB4) : T.card2);
    disc(x + 10, y + 9, 4, prime == 1 ? GREEN : T.sub);
    txt(prime == 1 ? "Prime actif" : prime == 0 ? "Sans Prime" : "Prime ?", x + 18, y + 1, Small, prime == 1 ? WHITE : T.sub);
}

static void drawChooser(const View& v)
{
    txt("Qui utilise Alexa ?", 200, 30, Title, T.text, Center);
    const int n = v.profiles.size();
    if (!n) {
        disc(200, 118, 44, T.soft);
        icon(0xe7fd, 200, 118, 72, T.accent);
    }
    // Au plus 4 comptes visibles, la rangée suit la sélection.
    const int first = n > 4 ? (int)std::fmin(std::fmax(v.cursor - 1, 0), n - 4) : 0, shown = (int)std::fmin(n, 4);
    const float gap = 92, x0 = 200 - (shown - 1) * gap / 2;
    for (int i = first; i < first + shown; i++) {
        const ProfileRow& p = v.profiles[i];
        const float x = x0 + (i - first) * gap;
        const bool on = i == v.cursor;
        if (on) {
            glow(x, 118, 43 + 1.5f * std::sin(s_frame * 0.08f), alpha(T.accent, 90));
            disc(x, 118, 40, T.accent);
            disc(x, 118, 37, T.bg);
        }
        avatar(p, x, 118, 34, T.bg);
        txt(fit(p.name, gap - 6, Body), x, 164, Body, on ? T.text : T.sub, Center);
        primeTag(p.prime, x, 185);
    }
    txt(v.pc ? (n ? "Clique sur un compte" : "Importe les comptes de ta 3DS") : n ? "Croix pour choisir, A pour valider" : "Ajoute ton premier compte", 200, 214, Small, T.sub, Center);
}
static Rect chooserRow(int i, int n) { const float h = n > 6 ? 28 : 32; return {10, 42.0f + i * h, 300, h - 4}; }
static void drawChooserBottom(const View& v)
{
    txt("Comptes", 16, 9, Title, T.text);
    const int n = v.profiles.size();
    for (int i = 0; i <= n + v.pc && i < 7; i++) {
        Rect r = chooserRow(i, n + 1 + v.pc);
        const bool on = i == v.cursor;
        slab(r.x, r.y, r.w, r.h, 13, on ? T.soft : T.card);
        icon(i < n ? 0xe7fd : i == n + 1 ? I_REFRESH : I_ADD, 30, r.y + 14, 20, on ? T.accent : T.text);
        txt(i < n ? fit(v.profiles[i].name, 160, Body) : i == n + 1 ? "Importer les comptes de ma 3DS" : "Ajouter un compte", 48, r.y + 5, Body, T.text);
        if (i < n) primeTag(v.profiles[i].prime, 302 - primeWidth(v.profiles[i].prime) / 2, r.y + (r.h - 18) / 2);
    }
}

static void drawTop(const View& v)
{
    screen(true, T.bg);
    s_top = true;
    slide(0, 0);
    backdrop(0, 240);
    bool active = v.busy || v.recording || v.speaking;
    const bool cooking = v.recipe && s_page == RecipePage;
    const bool talked = !s_log.empty() && s_frame - s_lastMsg < 60 * (cooking ? 6 : v.music ? 8 : 40);
    s_cardOn = (v.card || (v.lyricsOn && v.music && !talked) || (cooking && !talked)) && !v.linking && v.qr.empty();
    if (v.choosing && !v.linking) drawChooser(v);
    else if (v.linking || !v.qr.empty()) drawQr(v);
    else if (v.card) {  // une nouvelle fiche monte doucement
        static const Card* last = nullptr;
        static std::string title;
        static int since = 0, seen = 0;
        if (last != v.card || title != v.card->title || s_frame - seen > 1) since = s_frame;
        last = v.card;
        title = v.card->title;
        seen = s_frame;
        const float e = std::fmin(1, (s_frame - since) / 16.0f), rest = (1 - e) * (1 - e) * (1 - e);
        if (rest > 0) slide(0, 40 * rest);
        drawCard(v);
        slide(0, 0);
    } else if (talked || (!cooking && !s_log.empty() && active && s_frame - s_lastMsg < 60 * 60)) drawChat(v);
    else if (cooking) drawRecipeTop(v);
    else if (v.music) drawMusicTop(v);
    else if (v.pic[8]) drawPhoto(v);
    else drawClock(v);
    if (v.ringing || v.prefs.voice == 2) drawGlow(v);
    else if (v.prefs.voice == 0) {
        if (s_eye) shift(s_eye * 2, 0);  // l'onde passe devant le reste
        wave(204);
        if (s_eye) shift(s_eye, 0);
    }
}

// ---------------------------------------------------------------- Écran du bas : toucher
static float s_scroll[PageCount] = {0}, s_strip = 0;  // s_strip : bande des minuteurs en cours
static bool s_down = false, s_drag = false, s_long = false;
static int s_x0, s_y0, s_px, s_py, s_t0;
static int s_tab = 1;  // page Musique : 0 lecture, 1 radios, 2 carte SD
static int s_clock = 0;  // page Minuteurs : 0 minuteur, 1 alarme, 2 chronomètre
static int s_alarm = 7 * 60;  // heure réglée, en minutes
static bool s_seeking = false;
void showPlayer() { s_tab = 0; }
static int s_timer = 300;  // durée réglée, en secondes
static const int PRESETS[] = {60, 180, 300, 600, 900, 1800, 3600};
static const char* PRESET_NAMES[] = {"1 min", "3 min", "5 min", "10 min", "15 min", "30 min", "1 h"};

static const Rect R_MIC = {116, 12, 88, 88}, R_WRITE = {28, 26, 60, 60}, R_WAKE = {232, 26, 60, 60}, R_DEV = {92, 100, 136, 22}, R_CLOSE = {90, 178, 140, 38};
static const Rect R_SEG = {20, 6, 280, 28}, R_BAR = {10, 84, 300, 34}, R_CTRL = {10, 126, 300, 62};
constexpr int CTRL_X[5] = {40, 100, 160, 220, 280};
static const Rect R_TSEG = {20, 6, 280, 28}, R_ASET = {20, 94, 136, 30}, R_RSET = {164, 94, 136, 30}, R_LBTN = {196, 4, 120, 34}, R_MINUS = {14, 42, 44, 44}, R_PLUS = {176, 42, 44, 44}, R_START = {232, 44, 78, 40}, R_CGO = {70, 120, 84, 42}, R_CZERO = {166, 120, 84, 42};

// Page « Plus » : raccourcis vers les sous-pages
static const struct { const char* name; int icon; Page page; } TILES[] = {{"Recettes", I_CHEF, Recipes}, {"Listes", I_LIST, Lists}, {"Actualités", I_NEWS, News}, {"Calendrier", I_CAL, Calendar}, {"Notes", I_NOTES, Notes}, {"Ambiance", I_WAVES, Sounds}, {"Découvrir", I_CHAT, Discover}, {"Routines", I_ROUTINE, Routines}, {"Skills", I_SKILL, Skills},
                                                                         {"Appareils", I_SPEAKER, Devices}, {"Réglages", I_GEAR, SettingsPage}};
constexpr int TILE_COUNT = sizeof(TILES) / sizeof(*TILES);
static Rect tile(int i) { return {10.0f + (i % 3) * 102, 42.0f + (i / 3) * 51 - s_scroll[More], 96, 47}; }

static const Rect R_STAR = {270, 0, 50, 40}, R_BIG = {40, 88, 240, 34}, R_RPREV = {20, 134, 84, 52}, R_RREAD = {118, 134, 84, 52}, R_RNEXT = {216, 134, 84, 52};

static float maxScroll(const View& v);
void wheel(const View& v, float dy)
{
    if (s_page == Timers && v.alerts.size() > 2) s_strip += dy;
    else s_scroll[s_page] = std::fmin(maxScroll(v), std::fmax(0, s_scroll[s_page] + dy));
}

static bool pressed(const Rect& r) { return s_down && !s_drag && r.in(s_x0, s_y0); }

static std::vector<Rect> chips(const View& v)
{
    std::vector<Rect> c;
    float x[2] = {12, 12};
    for (auto& q : v.quick) {
        int row = x[1] < x[0] ? 1 : 0;
        float w = std::fmin(wid(q, Body) + 26, 220);
        c.push_back({x[row] - s_scroll[Home], 124.0f + row * 34, w, 29});
        x[row] += w + 8;
    }
    return c;
}
static Rect preset(int i) { return {12.0f + i * 66 - s_scroll[Timers], 94, 60, 28}; }
static Rect alertRect(int i) { return {12.0f + i * 152 - s_strip, 128, 144, 54}; }

struct Row {
    std::string label, value;
    Action::Kind kind;
    enum Look { Toggle, Value, Slider, Dots, Button } look;
    int on;
    int arg = 0;
};
static std::vector<Row> rows(const View& v)
{
    static const char* SENS[] = {"Faible", "Normale", "Forte"};
    static const char* LANGS[] = {"Auto", "Français", "English", "Español", "Deutsch", "Italiano"};
    static const char *FOND[] = {"Aurore", "Vif", "Uni"}, *VOIX[] = {"Onde", "Orbe", "Discrète"};
    static const char *SON[] = {"Stéréo", "Surround", "Mono"}, *RING[] = {"Classique", "Douce", "Carillon", "Insistante"}, *REST[] = {"Jamais", "45 s", "2 min", "5 min"};
    static const char* PICK[] = {"Jamais", "Si plusieurs", "Toujours"};
    const Prefs& p = v.prefs;
    std::vector<Row> r = {
        {"Appareil", v.devices.empty() ? "Aucun" : v.devices[v.sel].name, Action::Refresh, Row::Value, 0},
        {"Mot magique « Alexa »", "", Action::ToggleWake, Row::Toggle, p.wake},
        {"Sensibilité du mot magique", SENS[p.sens], Action::Sens, Row::Value, 0},
        {"Continuer la conversation", "", Action::Follow, Row::Toggle, p.follow},
        {"Volume", "", Action::Volume, Row::Slider, p.volume},
        {"Volume de la musique", std::to_string(p.music) + " %", Action::MusicVolume, Row::Value, 0},
        {"Son", SON[p.output % 3], Action::SoundMode, Row::Value, 0},
        {"Voix d'Alexa", "", Action::Speech, Row::Toggle, p.speech},
        {"Sonnerie", RING[p.ring % 4], Action::Ring, Row::Value, 0},
        {"Images et infos (Internet)", "", Action::Cards, Row::Toggle, p.cards},
        {"Petits sons", "", Action::Sounds, Row::Toggle, p.sounds},
        {"Langue", LANGS[p.lang], Action::Language, Row::Value, 0},
        {"Thème clair", "", Action::Theme, Row::Toggle, p.light},
        {"Cadre photo au repos", "", Action::Photos, Row::Toggle, p.photos},
        {"Couleur", "", Action::Accent, Row::Dots, p.accent},
        {"Effet verre", p.glass < 3 ? "Aucun" : p.glass < 45 ? "Léger" : p.glass < 80 ? "Moyen" : "Fort", Action::Glass, Row::Value, 0},
        {"Fond", FOND[p.backdrop % 3], Action::Backdrop, Row::Value, 0},
        {"Animation de la voix", VOIX[p.voice % 3], Action::VoiceFx, Row::Value, 0},
        {"Grands caractères", "", Action::BigText, Row::Toggle, p.big},
        {"Relief 3D (écran du haut)", "", Action::Depth, Row::Toggle, p.depth},
        {"Éteindre l'écran au repos", REST[p.dim % 4], Action::Dim, Row::Value, 0},
        {"Changer de compte", v.profile, Action::SwitchProfile, Row::Value, 0},
        {"Photo du compte", "Changer", Action::ProfilePhoto, Row::Value, 0},
        {"Choix du compte au départ", PICK[p.pick], Action::PickAccount, Row::Value, 0},
        {"Gérer mon abonnement Prime", "QR code", Action::ProfilePrime, Row::Value, 0},
        {"Diagnostic", "Voir", Action::Diagnostic, Row::Value, 0},
        {!v.linked ? "Relier mon compte Amazon" : v.pc ? "Compte et clé vocale" : "Compte, clé vocale, PC", "QR code", Action::Link, Row::Value, 0},
    };
    if (v.pc) {
        for (size_t i = 0; i < r.size(); i++)
            if (r[i].kind == Action::Dim) r.erase(r.begin() + i--);
        r.push_back({"Synchroniser avec ma 3DS", "Code", Action::PcSync, Row::Value, 0});
        for (size_t i = 0; i < v.extra.size(); i++) r.push_back({v.extra[i].first, v.extra[i].second, Action::Extra, Row::Value, 0, (int)i});
    }
    if (v.linked) r.push_back({v.confirmUnlink ? "Appuie encore pour confirmer" : "Déconnecter ce compte", "", Action::Unlink, Row::Button, 0});
    return r;
}

static float listY() { return s_page == Music ? 40 : 42; }
static float rowH() { return s_page == Music ? 38 : 44; }

static float maxScroll(const View& v)
{
    float view = TAB_Y - listY();
    switch (s_page) {
    case Home: {
        float r = 0;
        for (auto& c : chips(v)) r = std::fmax(r, c.x + s_scroll[Home] + c.w);
        return std::fmax(0, r + 12 - 320);
    }
    case Music: return s_tab == 0 ? 0 : std::fmax(0, (s_tab == 2 ? v.files : v.radios).size() * rowH() + 4 - view);
    case Timers: return s_clock ? 0 : 7 * 66 + 18 - 320;
    case More: return std::fmax(0, ((TILE_COUNT + 2) / 3) * 51 + 2 - view);
    case HomePage:
    case RecipePage:
    case PageCount: return 0;
    default: return std::fmax(0, v.list.rows.size() * rowH() + 4 - view);
    case SettingsPage: return std::fmax(0, rows(v).size() * rowH() + 24 - view);
    case Devices: return std::fmax(0, v.devices.size() * rowH() + 4 - view);
    }
    return 0;
}

static Action tap(const View& v, float x, float y, bool longPress)
{
    Action a;
    auto set = [&](Action::Kind k, int arg = 0) { a.kind = k; a.arg = arg; };
    if (y >= TAB_Y) {
        float e = 8;
        for (int i = 0; i < 5; i++) {
            if (x >= e && x < e + s_tabW[i]) setPage((Page)i);
            e += s_tabW[i];
        }
        return a;
    }
    if (isList(s_page)) {
        if (y < listY()) {
            if (x < 60) back();
            else if (R_LBTN.in(x, y) && !v.list.button.empty()) set(Action::ListButton);
            return a;
        }
        int i = (int)((y - listY() + s_scroll[s_page]) / rowH());
        if (i >= (int)v.list.rows.size()) return a;
        const ListRow& w = v.list.rows[i];
        if (longPress || ((w.look == ListRow::Check || w.look == ListRow::Trash) && x >= 264)) set(Action::RowLong, i);
        else if (w.value >= 0 && x >= 160 && x < 192) set(Action::RowStep, i * 2);
        else if (w.value >= 0 && x >= 224 && x < 256) set(Action::RowStep, i * 2 + 1);
        else if (w.more && x < 256) set(Action::RowOpen, i);
        else set(Action::Row, i);
        return a;
    }
    switch (s_page) {
    case RecipePage:
        if (R_STAR.in(x, y)) set(Action::Favorite);
        else if (y < 40) back();
        else if (R_BIG.in(x, y)) set(v.step ? Action::StepTimer : Action::ToCart);
        else if (R_RPREV.in(x, y)) set(Action::StepPrev);
        else if (R_RREAD.in(x, y)) set(Action::StepRead);
        else if (R_RNEXT.in(x, y)) set(Action::StepNext);
        break;
    case HomePage:
        if (y < 40) back();
        else if (y < 82 && v.home.power) set(Action::HomePower);
        else if (y >= 84 && y < 124 && (x < 70 || x > 250)) {
            if (v.home.thermo) set(Action::HomeTemp, x < 70 ? -1 : 1);
            else if (v.home.dim) set(Action::HomeDim, x > 250);
        } else if (y >= 124 && y < 158 && v.home.color) set(Action::HomeColor, (int)std::fmin(7, std::fmax(0, (x - 14) / 37)));
        else if (y >= 158 && v.home.white) set(Action::HomeWhite, (int)std::fmin(4, std::fmax(0, (x - 14) / 58)));
        break;
    case More:
        if (y < 40) break;
        for (int i = 0; i < TILE_COUNT; i++)
            if (tile(i).in(x, y)) setPage(TILES[i].page);
        break;
    case Home: {
        if (R_WRITE.in(x, y)) set(Action::Write);
        else if (R_WAKE.in(x, y)) set(Action::ToggleWake);
        else if (R_DEV.in(x, y)) setPage(Devices);
        auto c = chips(v);
        for (size_t i = 0; i < c.size(); i++)
            if (c[i].in(x, y)) set(longPress ? Action::EditQuick : Action::Quick, i);
        break;
    }
    case Music: {
        if (R_SEG.in(x, y)) {
            s_tab = (int)std::fmin(2, (x - R_SEG.x) * 3 / R_SEG.w);
            s_scroll[Music] = 0;
        } else if (s_tab == 0) {
            if (v.music && x >= 110 && x < 210 && y >= 98 && y < 124) set(Action::Lyrics);
            if (!R_CTRL.in(x, y)) break;
            int k = (int)std::fmin(4, (x - R_CTRL.x) / 60);
            if (k == 2) set(Action::PlayPause);
            else if ((k == 0 || k == 4) && v.canSkip) set(k ? Action::Next : Action::Previous);
            else if ((k == 1 || k == 3) && v.canSeek) set(Action::Seek, (int)std::fmax(0, v.posMs + (k == 1 ? -10000 : 10000)));
        } else if (y >= listY()) {
            int i = (int)((y - listY() + s_scroll[Music]) / rowH());
            if (i < (int)(s_tab == 2 ? v.files : v.radios).size()) set(s_tab == 2 ? Action::PlayFile : Action::PlayRadio, i);
        }
        break;
    }
    case Timers:
        if (R_TSEG.in(x, y)) s_clock = (int)std::fmin(2, (x - R_TSEG.x) * 3 / R_TSEG.w);
        else if (s_clock == 1) {
            if (y >= 42 && y < 88) {
                if (x < 50) s_alarm += 23 * 60;
                else if (x >= 98 && x < 144) s_alarm += 60;
                else if (x >= 174 && x < 220) s_alarm += s_alarm % 60 >= 5 ? -5 : 55;
                else if (x >= 270) s_alarm += s_alarm % 60 < 55 ? 5 : -55;
                s_alarm %= 1440;
            }
            if (R_ASET.in(x, y)) set(Action::AlarmSet, s_alarm);
            if (R_RSET.in(x, y)) set(Action::ReminderSet, s_alarm);
            for (int i = 0; i < (int)v.alerts.size(); i++)
                if (alertRect(i).in(x, y)) set(Action::TimerCancel, i);
        } else if (s_clock == 2) {
            if (R_CGO.in(x, y)) set(Action::ChronoToggle);
            if (R_CZERO.in(x, y)) set(Action::ChronoReset);
        } else {
            int step = s_timer < 300 ? 30 : s_timer < 1800 ? 60 : 300;
            if (R_MINUS.in(x, y)) s_timer = std::fmax(30, s_timer - (s_timer <= 300 ? 30 : s_timer <= 1800 ? 60 : 300));
            if (R_PLUS.in(x, y)) s_timer = std::fmin(24 * 3600, s_timer + step);
            if (R_START.in(x, y)) set(Action::TimerStart, s_timer);
            for (int i = 0; i < 7; i++)
                if (preset(i).in(x, y)) set(Action::TimerStart, PRESETS[i]);
            for (int i = 0; i < (int)v.alerts.size(); i++)
                if (alertRect(i).in(x, y)) set(Action::TimerCancel, i);
        }
        break;
    default: break;
    case Devices:
        if (y < listY()) {
            if (x < 60) setPage(SettingsPage);
            else if (x > 200) set(Action::Refresh);
        } else {
            int i = (int)((y - listY() + s_scroll[Devices]) / rowH());
            if (i < (int)v.devices.size()) set(Action::Select, i);
        }
        break;
    case SettingsPage: {
        if (y < listY()) break;
        auto r = rows(v);
        int i = (int)((y - listY() + s_scroll[SettingsPage]) / rowH());
        if (i >= (int)r.size()) break;
        if (i == 0) setPage(Devices);
        else if (r[i].look == Row::Slider) {
            if (x > 130) set(Action::Volume, (int)std::fmin(100, std::fmax(0, (x - 150) / 140 * 100)) / 5 * 5);
        } else
            set(r[i].kind, r[i].arg);
        break;
    }
    }
    return a;
}

static Rect chooserRow(int i, int n);
Action touch(const View& v, bool down, bool held, int x, int y)
{
    Action a;
    if (v.choosing && !v.linking) {
        const int n = v.profiles.size();
        for (int i = 0; down && i <= n + v.pc && i < 7; i++)
            if (chooserRow(i, n + 1 + v.pc).in(x, y)) {
                a.kind = i < n ? Action::ChooseProfile : i == n + 1 ? Action::PcSync : Action::AddProfile;
                a.arg = i;
            }
        s_down = false;
        return a;
    }
    if (down) {
        s_down = true;
        s_drag = s_long = false;
        s_x0 = s_px = x;
        s_y0 = s_py = y;
        s_t0 = s_frame;
        s_seeking = !v.linking && s_page == Music && s_tab == 0 && v.canSeek && R_BAR.in(x, y) && !(x >= 110 && x < 210 && y >= 104);
        if (!v.linking && v.qr.empty() && s_page == Home && R_MIC.in(x, y)) {
            a.kind = v.speaking || v.ringing ? Action::StopSound : Action::MicDown;
            s_down = false;
        }
        return a;
    }
    if (!s_down) return a;
    if (s_seeking) {  // curseur du morceau : il suit le stylet, le saut se fait quand on le lève
        if (held) s_px = x;
        else {
            s_down = s_seeking = false;
            a.kind = Action::Seek;
            a.arg = (int)(v.lenMs * std::fmin(1, std::fmax(0, (s_px - 20) / 280.0f)));
        }
        return a;
    }
    if (held) {
        if (std::abs(x - s_x0) + std::abs(y - s_y0) > 9) s_drag = true;
        if (s_drag && !v.linking && s_y0 < TAB_Y) {
            const bool strip = s_page == Timers && s_y0 >= 126;
            float& s = strip ? s_strip : s_scroll[s_page];
            s = std::fmin(strip ? std::fmax(0, v.alerts.size() * 152 + 16.0f - 320) : maxScroll(v), std::fmax(0, s + (s_page == Home || s_page == Timers ? s_px - x : s_py - y)));
        }
        s_px = x;
        s_py = y;
        int t = s_frame - s_t0;
        if (!s_drag && !v.linking && (s_page == Home || s_page == Items) && !s_long && t > 40) {
            s_long = true;
            a = tap(v, s_x0, s_y0, true);
            if (a.kind != Action::EditQuick && a.kind != Action::RowLong) a = Action();
            else s_down = false;
        }
        if (!s_drag && s_page == Timers && t > 25 && t % 5 == 0 && s_clock == 0 && (R_MINUS.in(x, y) || R_PLUS.in(x, y))) {  // appui maintenu : défile vite
            tap(v, x, y, false);
            s_long = true;
        }
        return a;
    }
    s_down = false;
    if (s_drag || (s_long && s_page == Timers)) return a;
    if (v.linking || !v.qr.empty()) {
        if (R_CLOSE.in(s_x0, s_y0)) a.kind = Action::CloseLink;
        return a;
    }
    return tap(v, s_x0, s_y0, false);
}

// ---------------------------------------------------------------- Écran du bas : dessin
static void segment(const Rect& r, const char* const names[3], int sel)
{
    float w = std::floor(r.w / 3);
    slab(r.x, r.y, r.w, r.h, 14, T.card);
    slab(r.x + sel * w + 2, r.y + 2, w - 3, r.h - 4, 12, T.accent);
    for (int i = 0; i < 3; i++) txt(names[i], r.x + i * w + w / 2, r.y + 6, Small, i == sel ? T.onAccent : T.sub, Center);
}

static void drawHome(const View& v)
{
    const float cx = 160, cy = 56;
    bool stop = v.speaking || v.ringing;
    Color c = v.recording ? RED : !v.linked ? T.card2 : T.accent;
    const bool ball = v.prefs.voice == 1 && s_fx > 0.05f && !v.ringing;
    if (ball) orb(cx, cy);
    else if (v.recording || v.speaking) {
        float k = v.recording ? std::fmin(1, v.level * 2.5f) : 0.5f + 0.5f * std::sin(s_frame * 0.12f);
        glow(cx, cy, 42 + 11 * k, alpha(c, 50));
        glow(cx, cy, 40 + 6 * k, alpha(c, 80));
    } else
        disc(cx, cy, 42, mix(T.bg, c, 0.2f));
    if (!ball) disc(cx, cy, 36, c);
    Color ink = v.recording || ball ? WHITE : v.linked ? T.onAccent : T.sub;
    if (v.busy && v.linked && !stop)
        for (int i = 0; i < 3; i++) disc(cx - 13 + i * 13, cy - std::floor(5 * std::fmax(0, std::sin(s_frame * 0.14f - i * 0.8f))), 4, ink);
    else icon(stop ? I_STOP : I_MIC, cx, cy, 36, ink);

    disc(58, 56, 25, pressed(R_WRITE) ? T.card2 : T.card);
    icon(I_KEYS, 58, 56, 20, T.text);
    disc(262, 56, 25, v.prefs.wake ? T.accent : T.card);
    icon(I_WAVES, 262, 56, 20, v.prefs.wake ? T.onAccent : T.sub);
    txt("Écrire", 58, 84, Small, T.sub, Center);
    txt(v.prefs.wake ? "Mot magique" : "Désactivé", 262, 84, Small, T.sub, Center);
    std::string h = v.recording ? "Je t'écoute..." : stop ? "Appuie pour arrêter" : v.busy ? v.status : !v.linked ? "Compte non relié" : v.devices.empty() ? "" : v.devices[v.sel].name;
    h = fit(h, 150, Small);
    float w = wid(h, Small);
    txt(h, 160, 102, Small, T.sub, Center);
    if (!v.recording && !stop && !v.busy && v.linked) icon(I_RIGHT, 160 + w / 2 + 9, 110, 20, T.sub);

    auto cs = chips(v);
    for (size_t i = 0; i < cs.size(); i++) {
        const Rect& r = cs[i];
        if (r.x > 320 || r.x + r.w < 0) continue;
        bool p = pressed(r);
        slab(r.x, r.y, r.w, r.h, 14, p ? T.accent : T.card);
        txt(fit(v.quick[i], r.w - 20, Body), r.x + r.w / 2, r.y + 5, Body, p ? T.onAccent : T.text, Center);
    }
}

static void drawPlayer(const View& v)
{
    if (!v.music) {
        icon(I_NOTE, 160, 88, 36, T.sub);
        txt("Rien en lecture", 160, 112, Body, T.text, Center);
        txt("Choisis une radio, ou dis « Alexa, mets de la musique »", 160, 134, Small, T.sub, Center);
        return;
    }
    txt(fit(v.song, 290, Title), 160, 38, Title, T.text, Center);
    txt(fit(v.music == 1 ? "Chargement..." : v.artist, 290, Body), 160, 62, Body, T.sub, Center);
    // Barre de progression
    float p = v.lenMs > 0 ? std::fmin(1, (float)v.posMs / v.lenMs) : 0;
    long long at = v.posMs;
    if (s_seeking) {
        p = std::fmin(1, std::fmax(0, (s_px - 20) / 280.0f));
        at = (long long)(v.lenMs * p);
    }
    slab(20, 95, 280, 6, 3, T.card2);
    if (v.lenMs > 0) {
        if (p * 280 > 6) slab(20, 95, std::floor(280 * p), 6, 3, T.accent);
        if (v.canSeek) disc(std::floor(20 + 280 * p), 98, s_seeking ? 10 : 7, T.accent);
        txt(clockText(at, true), 20, 106, Small, s_seeking ? T.accent : T.sub);
        txt(clockText(v.lenMs, true), 300, 106, Small, T.sub, Right);
    } else {
        txt(clockText(at, true), 20, 106, Small, T.sub);
        txt("En direct", 300, 106, Small, T.sub, Right);
    }
    slab(118, 103, 84, 20, 10, v.lyricsOn ? T.accent : T.card);
    txt(v.lyricsBusy ? "..." : "Paroles", 160, 105, Small, v.lyricsOn ? T.onAccent : T.text, Center);
    // Commandes
    static const int IC[5] = {I_PREV, I_BACK10, 0, I_FWD10, I_NEXT};
    for (int i = 0; i < 5; i++) {
        if (i == 2) continue;
        bool on = i == 0 || i == 4 ? v.canSkip : v.canSeek;
        Rect r = {CTRL_X[i] - 30.0f, 126, 60, 62};
        disc(CTRL_X[i], 157, 21, on && pressed(r) ? T.card2 : T.card);
        icon(IC[i], CTRL_X[i], 157, 20, on ? T.text : T.card2);
    }
    disc(160, 157, 28, T.accent);
    icon(v.music == 3 ? I_PLAY : I_PAUSE, 160, 157, 36, T.onAccent);
}

static void drawMusic(const View& v)
{
    if (s_tab == 0) drawPlayer(v);
    const auto& list = s_tab == 2 ? v.files : v.radios;
    int on = s_tab == 2 ? v.playingFile : v.playing;
    for (size_t i = 0; i < list.size() && s_tab; i++) {
        float y = listY() + i * rowH() - s_scroll[Music];
        if (y < 0 || y > TAB_Y) continue;
        Rect r = {10, y, 300, rowH() - 5};
        bool me = (int)i == on && v.music;
        slab(r.x, r.y, r.w, r.h, 12, me ? T.soft : pressed(r) ? T.card2 : T.card);
        icon(me ? I_WAVES : s_tab == 2 ? I_NOTE : I_RADIO, 30, y + 16, 20, me ? T.accent : T.sub);
        Raw raw;
        txt(fit(list[i], 250, Body), 48, y + 7, Body, T.text);
    }
    if (s_tab && list.empty()) {
        txt(s_tab == 2 ? "Mets tes MP3 dans le dossier" : "Aucune radio", 160, 90, Body, T.sub, Center);
        if (s_tab == 2) txt(v.pc ? "Musique de Windows." : "« music » de la carte SD.", 160, 108, Body, T.sub, Center);
    }
    backdrop(0, 37);
    const char* N[] = {"Lecture", "Radios", v.pc ? "Mes MP3" : "Carte SD"};
    segment(R_SEG, N, s_tab);
}

static void drawTimers(const View& v)
{
    static const char* N[] = {"Minuteur", "Alarme", "Chrono"};
    segment(R_TSEG, N, s_clock);
    if (s_clock == 1) {
        auto knob = [&](float x, int ic) {
            disc(x, 65, 18, T.card);
            icon(ic, x, 65, 20, T.text);
        };
        char b[24];
        knob(28, I_MINUS);
        snprintf(b, sizeof(b), "%02d", s_alarm / 60);
        txt(b, 74, 43, Big, T.text, Center);
        knob(120, I_ADD);
        txt(":", 158, 41, Big, T.sub, Center);
        knob(198, I_MINUS);
        snprintf(b, sizeof(b), "%02d", s_alarm % 60);
        txt(b, 243, 43, Big, T.text, Center);
        knob(290, I_ADD);
        slab(R_ASET.x, R_ASET.y, R_ASET.w, R_ASET.h, 15, pressed(R_ASET) ? mix(T.accent, T.text, 0.3f) : T.accent);
        txt("Mettre l'alarme", R_ASET.x + R_ASET.w / 2, R_ASET.y + 6, Body, T.onAccent, Center);
        slab(R_RSET.x, R_RSET.y, R_RSET.w, R_RSET.h, 15, pressed(R_RSET) ? T.card2 : T.card);
        txt("Rappel...", R_RSET.x + R_RSET.w / 2, R_RSET.y + 6, Body, T.text, Center);
        for (int i = 0; i < (int)v.alerts.size(); i++) {
            Rect r = alertRect(i);
            alertCard(v.alerts[i], r.x, r.y, r.w, r.h, true);
        }
        return;
    }
    if (s_clock == 2) {
        char c[8];
        snprintf(c, sizeof(c), ".%lld", v.chronoMs / 100 % 10);
        txt(clockText(v.chronoMs, true) + c, 160, 58, Big, T.text, Center);
        slab(R_CGO.x, R_CGO.y, R_CGO.w, R_CGO.h, 21, v.chronoOn ? T.card2 : T.accent);
        icon(v.chronoOn ? I_PAUSE : I_PLAY, R_CGO.x + 42, R_CGO.y + 21, 20, v.chronoOn ? T.text : T.onAccent);
        slab(R_CZERO.x, R_CZERO.y, R_CZERO.w, R_CZERO.h, 21, pressed(R_CZERO) ? T.card2 : T.card);
        txt("Zéro", R_CZERO.x + 42, R_CZERO.y + 12, Body, T.text, Center);
        return;
    }
    disc(36, 64, 20, pressed(R_MINUS) ? T.card2 : T.card);
    icon(I_MINUS, 36, 64, 20, T.text);
    disc(198, 64, 20, pressed(R_PLUS) ? T.card2 : T.card);
    icon(I_ADD, 198, 64, 20, T.text);
    txt(clockText(s_timer * 1000LL), 117, 42, s_timer >= 3600 ? Title : Big, T.text, Center);
    slab(R_START.x, R_START.y, R_START.w, R_START.h, 20, pressed(R_START) ? mix(T.accent, T.text, 0.3f) : T.accent);
    txt("Lancer", R_START.x + R_START.w / 2, R_START.y + 11, Body, T.onAccent, Center);
    for (int i = 0; i < 7; i++) {
        Rect r = preset(i);
        bool p = pressed(r);
        slab(r.x, r.y, r.w, r.h, 14, p ? T.accent : T.card);
        txt(PRESET_NAMES[i], r.x + r.w / 2, r.y + 6, Small, p ? T.onAccent : T.text, Center);
    }
    for (int i = 0; i < (int)v.alerts.size(); i++) {
        Rect r = alertRect(i);
        alertCard(v.alerts[i], r.x, r.y, r.w, r.h, true);
    }
    if (v.alerts.empty()) txt("Ou dis « Alexa, minuteur 10 minutes »", 160, 146, Body, T.sub, Center);
}

static void drawDevices(const View& v)
{
    for (size_t i = 0; i < v.devices.size(); i++) {
        float y = listY() + i * rowH() - s_scroll[Devices];
        if (y < -40 || y > TAB_Y) continue;
        bool on = (int)i == v.sel;
        Rect r = {10, y, 300, rowH() - 5};
        slab(r.x, r.y, r.w, r.h, 13, on ? T.soft : pressed(r) ? T.card2 : T.card);
        disc(32, y + 20, 14, on ? T.accent : T.card2);
        icon(I_SPEAKER, 32, y + 20, 20, on ? T.onAccent : T.text);
        txt(fit(v.devices[i].name, 205, Body), 54, y + 3, Body, T.text);
        disc(58, y + 28, 3, v.devices[i].online ? GREEN : RED);
        txt(fit(v.devices[i].sub, 210, Small), 67, y + 20, Small, T.sub);
        if (on) icon(I_CHECK, 290, y + 20, 20, T.accent);
    }
    backdrop(0, 40);
    icon(I_LEFT, 22, 21, 20, T.text);
    txt("Appareils", 40, 9, Title, T.text);
    slab(208, 8, 104, 27, 13, T.card);
    icon(I_REFRESH, 224, 21, 20, T.accent);
    txt("Actualiser", 270, 14, Small, T.text, Center);
    if (v.devices.empty()) txt("Relie d'abord ton compte.", 160, 100, Body, T.sub, Center);
}

static void drawSettings(const View& v)
{
    float y = listY() - s_scroll[SettingsPage];
    for (auto& x : rows(v)) {
        if (y > -40 && y < TAB_Y) {
            Rect rr = {10, y, 300, rowH() - 5};
            slab(rr.x, rr.y, rr.w, rr.h, 13, pressed(rr) && x.look != Row::Slider ? T.card2 : T.card);
            const float room = x.look == Row::Toggle ? 226 : x.look == Row::Slider ? 118 : x.look == Row::Dots ? 146 : x.look == Row::Value ? 252 - std::fmin(150, wid(x.value, Body)) : 270;
            txt(fit(x.label, room, Body), 24, y + 11, Body, x.look == Row::Button ? RED : T.text);
            float cy = y + 19;
            switch (x.look) {
            case Row::Toggle: toggle(260, cy - 11, x.on); break;
            case Row::Value:
                txt(fit(x.value, 150, Body), 284, y + 11, Body, T.accent, Right);
                icon(I_RIGHT, 296, cy + 1, 20, T.sub);
                break;
            case Row::Slider: {
                float k = std::floor(140 * x.on / 100.0f);
                slab(150, cy - 3, 140, 6, 3, T.card2);
                if (k > 6) slab(150, cy - 3, k, 6, 3, T.accent);
                disc(150 + k, cy, 9, T.accent);
                break;
            }
            case Row::Dots:
                for (int i = 0; i < 5; i++) {
                    if (i == x.on) {
                        disc(190 + i * 25, cy, 11, T.text);
                        disc(190 + i * 25, cy, 9, T.card);
                    }
                    disc(190 + i * 25, cy, 7, ACCENTS[i]);
                }
                break;
            case Row::Button: break;
            }
        }
        y += rowH();
    }
    if (y < TAB_Y) txt((v.pc ? "ALXamz pour PC, non officiel - " : "ALXamz, non officiel - ") + v.build, 160, y + 2, Small, T.sub, Center);
    backdrop(0, 40);
    txt("Réglages", 16, 9, Title, T.text);
}

static void drawMore()
{
    for (int i = 0; i < TILE_COUNT; i++) {
        Rect r = tile(i);
        slab(r.x, r.y, r.w, r.h, 16, pressed(r) ? T.card2 : T.card);
        icon(TILES[i].icon, r.x + r.w / 2, r.y + 16, 20, T.accent);
        txt(TILES[i].name, r.x + r.w / 2, r.y + 28, Small, T.text, Center);
    }
    backdrop(0, 40);
    txt("Plus", 16, 9, Title, T.text);
}

static Color hex(unsigned c) { return rgb(c >> 16 & 255, c >> 8 & 255, c & 255); }

static void drawHomePage(const View& v)
{
    const HomeView& h = v.home;
    icon(I_LEFT, 22, 21, 20, T.text);
    txt(fit(h.name, 260, Title), 40, 9, Title, T.text);
    if (h.power) {
        slab(10, 44, 300, 36, 13, h.on ? T.soft : T.card);
        txt(h.on ? "Allumé" : "Éteint", 26, 53, Body, T.text);
        toggle(260, 51, h.on);
    } else
        txt(h.info.empty() ? "" : "Actuellement : " + h.info, 160, 52, Body, T.sub, Center);
    if (h.dim || h.thermo) {
        for (int i = 0; i < 2; i++) {
            disc(i ? 280 : 40, 104, 19, T.card);
            icon(i ? I_ADD : I_MINUS, i ? 280 : 40, 104, 20, T.text);
        }
        if (h.thermo) {
            char b[16];
            snprintf(b, sizeof(b), "%.1f°", h.target);
            txt(h.target > 0 ? b : "--", 160, 82, Big, T.text, Center);
        } else {
            const int p = h.bright < 0 ? 100 : h.bright;
            slab(74, 101, 172, 6, 3, T.card2);
            slab(74, 101, std::fmax(6, 172 * p / 100), 6, 3, T.accent);
            txt(std::to_string(p) + " %", 160, 110, Small, T.sub, Center);
        }
    }
    if (h.color)
        for (int i = 0; i < 8; i++) disc(32 + i * 37, 141, 14, hex(COLORS[i].rgb));
    if (h.white)
        for (int i = 0; i < 5; i++) slab(14 + i * 59, 164, 54, 22, 11, hex(WHITES[i].rgb));
}

static void drawRecipe(const View& v)
{
    if (!v.recipe) return;
    const Recipe& r = *v.recipe;
    const int n = r.steps.size();
    icon(I_LEFT, 22, 21, 20, T.text);
    txt(fit(r.title, 225, Title), 40, 9, Title, T.text);
    icon(v.favorite ? I_STAR : I_STAR_OFF, 296, 21, 20, v.favorite ? T.accent : T.sub);
    txt(v.step ? "Étape " + std::to_string(v.step) + " sur " + std::to_string(n) : "Ingrédients", 160, 44, Body, T.sub, Center);
    slab(40, 70, 240, 6, 3, T.card2);
    if (v.step) slab(40, 70, std::floor(240.0f * v.step / n), 6, 3, T.accent);
    const int sec = v.step ? recipe::timerIn(r.steps[v.step - 1]) : 0;
    if (!v.step || sec) {
        slab(R_BIG.x, R_BIG.y, R_BIG.w, R_BIG.h, 17, pressed(R_BIG) ? T.card2 : T.soft);
        icon(v.step ? I_TIMER : I_CART, 64, 105, 20, T.accent);
        txt(v.step ? "Minuteur de " + clockText(sec * 1000LL) : "Ajouter à ma liste de courses", 80, 96, Body, T.text);
    }
    const bool last = v.step >= n;
    auto key = [&](const Rect& k, int ic, const char* label, bool on, bool main) {
        slab(k.x, k.y, k.w, k.h, 18, main ? T.accent : pressed(k) ? T.card2 : T.card);
        Color c = main ? T.onAccent : on ? T.text : T.card2;
        icon(ic, k.x + k.w / 2, k.y + 19, 20, c);
        txt(label, k.x + k.w / 2, k.y + 32, Small, c, Center);
    };
    key(R_RPREV, I_LEFT, "Avant", v.step > 0, false);
    key(R_RREAD, I_VOLUME, "Lire", true, false);
    key(R_RNEXT, last ? I_CHECK : I_RIGHT, last ? "Terminé" : "Suite", true, true);
}

static void drawList(const View& v)
{
    const ListPage& l = v.list;
    for (size_t i = 0; i < l.rows.size(); i++) {
        float y = listY() + i * rowH() - s_scroll[s_page];
        if (y < -4 || y > TAB_Y) continue;
        const ListRow& w = l.rows[i];
        Rect r = {10, y, 300, rowH() - 5};
        bool lit = w.look == ListRow::Toggle && w.on;
        slab(r.x, r.y, r.w, r.h, 13, lit ? T.soft : pressed(r) ? T.card2 : T.card);
        const bool check = w.look == ListRow::Check;
        if (!check) disc(32, y + 20, 14, lit ? T.accent : T.card2);
        if (check) icon(w.on ? I_BOXED : I_BOX, 32, y + 20, 20, w.on ? T.accent : T.text);
        else icon(w.icon, 32, y + 20, 20, lit ? T.onAccent : w.faded ? T.sub : T.text);
        const bool mine = s_page == House || s_page == Lists || s_page == Items || s_page == Notes || s_page == News || s_page == Calendar || (s_page == Recipes && w.icon != 0xe00a) || (s_page == Skills);  // contenu
        float room = w.value >= 0 ? 104 : w.look == ListRow::Plain ? 246 : 196;
        const bool act = s_page == Items && w.icon == I_TRASH;
        std::string title;
        {
            Raw raw(mine && !act);
            title = fit(w.title, room, Body);
        }
        gfx::text(title, 54, y + (w.sub.empty() ? 11 : 3), Body, w.faded ? T.sub : T.text);
        Raw raw(s_page == News || s_page == Calendar);
        if (!w.sub.empty()) txt(fit(w.sub, room, Small), 54, y + 20, Small, T.sub);
        if (w.value >= 0) {
            disc(176, y + 20, 13, T.card2);
            icon(I_MINUS, 176, y + 20, 20, T.text);
            txt(std::to_string(w.value) + "%", 208, y + 12, Small, T.text, Center);
            disc(240, y + 20, 13, T.card2);
            icon(I_ADD, 240, y + 20, 20, T.text);
        }
        if (w.look == ListRow::Toggle) toggle(262, y + 9, w.on);
        if (check || w.look == ListRow::Trash) icon(I_TRASH, 287, y + 20, 20, T.sub);
        if (w.look == ListRow::Arrow) icon(I_RIGHT, 292, y + 20, 20, T.sub);
    }
    if (l.rows.empty()) {
        if (l.loading)
            for (int i = 0; i < 3; i++) disc(142 + i * 18, 110 - std::floor(6 * std::fmax(0, std::sin(s_frame * 0.14f - i * 0.8f))), 5, T.accent);
        else {
            auto lines = wrap(l.empty, 270, Body);
            for (size_t i = 0; i < lines.size(); i++) txt(lines[i], 160, 100 - lines.size() * 9 + i * 18, Body, T.sub, Center);
        }
    }
    backdrop(0, 40);
    const bool sub = s_page > More;
    if (sub) icon(I_LEFT, 22, 21, 20, T.text);
    const std::string button = L(l.button);
    float bw = button.empty() ? 0 : wid(button, Small) + 26;
    Raw named(s_page == Items || s_page == SkillPage);
    txt(fit(l.title, 290 - bw - (sub ? 24 : 0), Title), sub ? 40 : 16, 9, Title, T.text);
    if (bw > 0) {
        slab(312 - bw, 8, bw, 27, 13, pressed(R_LBTN) ? T.accent : T.card);
        gfx::text(button, 312 - bw / 2, 14, Small, l.loading ? T.sub : T.text, Center);
    }
}

static void drawBottom(const View& v)
{
    screen(false, T.bg);
    s_top = false;
    backdrop(0, 240);
    if (v.choosing && !v.linking) return drawChooserBottom(v);
    if (v.linking) {
        txt("Relier ton compte", 160, 14, Title, T.text, Center);
        static const char* S[] = {"Scanne le QR code du haut.", "Connecte-toi sur le site d'Amazon.", "Colle l'adresse de la page d'arrivée."};
        for (int i = 0; i < 3; i++) {
            float y = 52 + i * 40;
            slab(14, y, 292, 34, 15, T.card);
            disc(34, y + 17, 11, T.accent);
            txt(std::to_string(i + 1), 34, y + 8, Body, T.onAccent, Center);
            txt(S[i], 54, y + 8, Body, T.text);
        }
        slab(R_CLOSE.x, R_CLOSE.y, R_CLOSE.w, R_CLOSE.h, 19, pressed(R_CLOSE) ? T.accent : T.card2);
        txt("Fermer", 160, R_CLOSE.y + 10, Body, T.text, Center);
        return;
    }
    if (!v.qr.empty()) {
        txt(fit(v.qrTitle, 300, Title), 160, 14, Title, T.text, Center);
        auto lines = wrap(v.qrHelp, 280, Body);
        for (size_t i = 0; i < lines.size() && i < 6; i++) txt(lines[i], 160, 52 + i * 19, Body, T.sub, Center);
        slab(R_CLOSE.x, R_CLOSE.y, R_CLOSE.w, R_CLOSE.h, 19, pressed(R_CLOSE) ? T.accent : T.card2);
        txt("Fermer", 160, R_CLOSE.y + 10, Body, T.text, Center);
        return;
    }
    // La page arrive en glissant : de côté entre onglets, d'en bas pour une sous-page.
    static Page before = Home;
    static int since = -100;
    static float fromX = 0, fromY = 0;
    if (s_page != before) {
        const int a = tabOf(before), b = tabOf(s_page);
        fromX = a == b ? 0 : b > a ? 46 : -46;
        fromY = a == b ? (s_page > More && before <= More ? 34 : -20) : 0;
        since = s_frame;
        before = s_page;
    }
    const float e = std::fmin(1, (s_frame - since) / 15.0f), rest = (1 - e) * (1 - e) * (1 - e);
    if (rest > 0) slide(fromX * rest, fromY * rest);
    switch (s_page) {
    case More: drawMore(); break;
    case RecipePage: drawRecipe(v); break;
    case HomePage: drawHomePage(v); break;
    default: drawList(v); break;
    case Home: drawHome(v); break;
    case Music: drawMusic(v); break;
    case Timers: drawTimers(v); break;
    case SettingsPage: drawSettings(v); break;
    case Devices: drawDevices(v); break;
    }
    slide(0, 0);
    // Onglets : l'onglet choisi s'élargit et montre son nom.
    backdrop(TAB_Y - 1, 240);
    slab(8, TAB_Y + 2, 304, 40, 20, T.card);
    static const char* N[] = {"Accueil", "Musique", "Maison", "Minuteurs", "Plus"};
    static const int IC[] = {I_HOME, I_NOTE, I_HOUSE, I_TIMER, I_APPS};
    float x = 8;
    for (int i = 0; i < 5; i++) {
        bool on = i == tabOf(s_page);
        s_tabW[i] += ((on ? 104 : 50) - s_tabW[i]) * 0.3f;
        if (std::fabs((on ? 104 : 50) - s_tabW[i]) < 0.6f) s_tabW[i] = on ? 104 : 50;
        float w = s_tabW[i], cy = TAB_Y + 22;
        if (w > 52) slab(x + 4, TAB_Y + 6, w - 8, 32, 16, alpha(T.soft, (int)(std::fmin(255, (w - 50) * 4.8f) * (T.soft >> 24) / 255)));
        if (on && w > 96) {
            float tw = wid(N[i], Small) + 24, l = x + (w - tw) / 2;
            icon(IC[i], l + 9, cy, 20, T.accent);
            txt(N[i], l + 24, cy - 8, Small, T.text);
        } else
            icon(IC[i], x + w / 2, cy, 20, on ? T.accent : T.sub);
        if ((i == 1 && v.music == 2 && !on) || (i == 3 && !v.alerts.empty() && !on)) disc(x + w / 2 + 11, cy - 9, 3, T.accent);
        x += w;
    }
}

void picture(int, const Picture&) {}
void draw(const View& v)
{
    s_frame++;
    theme(v.prefs);
    feel(v);
    s_scroll[s_page] = std::fmin(s_scroll[s_page], maxScroll(v));
    s_strip = std::fmin(s_strip, std::fmax(0, v.alerts.size() * 152 + 16.0f - 320));
    if (s_big != (v.prefs.big != 0)) {
        s_big = v.prefs.big;
        for (auto& l : s_log) {
            const float born = l.born;
            l = lay(l.who, std::string(l.text));
            l.born = born;
        }
        measure();
        s_chat = 0;
    }
    begin();
    // Pas de relief pour un QR code : le téléphone verrait les deux images à la fois.
    const float relief = stereo(v.prefs.depth && !v.linking && v.qr.empty());
    s_eye = std::floor(relief * 3 + 0.5f);
    drawTop(v);
    if (s_eye > 0) {
        s_eye = -s_eye;
        rightEye();
        drawTop(v);
    }
    s_eye = 0;
    slide(0, 0);
    drawBottom(v);
    end();
}
} // namespace ui
