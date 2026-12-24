// Interface de la version PC : une seule fenêtre, menu à gauche, page au centre, fiche à droite, lecteur en bas.
// Tout est redessiné à chaque image. Chaque élément dessiné déclare sa zone cliquable, utilisée à l'image suivante.
#include "ui.h"
#include "remote.h"
#include "qrcodegen.h"
#include "3ds.h"
#include "audio.h"
#include "gfx.h"
#include "gfx_pc.h"
#include "images.h"
#include "lang.h"
#include "platform.h"
#include "util.h"
#include "window.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <map>
#include <unordered_map>
using namespace gfx;

namespace ui {
const Swatch COLORS[8] = {{"red", 0xE53935}, {"orange", 0xFB8C00}, {"yellow", 0xFDD835}, {"green", 0x43A047}, {"cyan", 0x26C6DA}, {"blue", 0x1E63E9}, {"purple", 0x8E24AA}, {"pink", 0xF48FB1}};
const Swatch WHITES[5] = {{"warm_white", 0xFFC070}, {"soft_white", 0xFFD9A8}, {"white", 0xFFF1E0}, {"daylight_white", 0xF3F6FF}, {"cool_white", 0xD6E4FF}};

enum Ico {
    I_ADD = 0xe145, I_ALARM = 0xe855, I_CHAT = 0xe0b7, I_CHECK = 0xe5ca, I_RIGHT = 0xe5cc, I_LEFT = 0xe5cb, I_UP = 0xe5ce, I_DOWN = 0xe5cf, I_CLOSE = 0xe5cd, I_CLOUD = 0xe2bd,
    I_WAVES = 0xe1b8, I_HOME = 0xe88a, I_MIC = 0xe029, I_NOTE = 0xe405, I_PAUSE = 0xe034, I_PLAY = 0xe037, I_RADIO = 0xe03e, I_REFRESH = 0xe5d5, I_MINUS = 0xe15b, I_GEAR = 0xe8b8,
    I_NEXT = 0xe044, I_PREV = 0xe045, I_SPEAKER = 0xe32d, I_STOP = 0xe047, I_TIMER = 0xe425, I_SUN = 0xe430, I_HOUSE = 0xea44, I_LIST = 0xe6b1, I_ROUTINE = 0xea0b, I_SKILL = 0xe87b,
    I_NEWS = 0xeb81, I_CAL = 0xe878, I_NOTES = 0xf1fc, I_CHEF = 0xe56c, I_STAR = 0xe838, I_STAR_OFF = 0xe83a, I_VOLUME = 0xe050, I_CART = 0xe8cc, I_TRASH = 0xe872, I_BACK10 = 0xe059,
    I_FWD10 = 0xe056, I_PERSON = 0xe7fd, I_SYNC = 0xe627, I_SEND = 0xe163, I_EDIT = 0xe3c9, I_LINK = 0xe89e, I_BULB = 0xe0f0, I_IDEA = 0xe8b6
};

struct Theme { Color bg, side, card, card2, line, text, sub, accent, onAccent, soft, glow1, glow2; bool light; Color glow3, solid, pane; bool glass; };  // solid : bulles et menus, toujours lisibles ; pane : teinte du verre
static Theme T;
static const Color ACCENTS[] = {rgb(0x4C, 0xB4, 0xFF), rgb(0x8B, 0x7C, 0xFF), rgb(0xFF, 0x7A, 0x9A), rgb(0x45, 0xD0, 0x8A), rgb(0xFF, 0xAE, 0x3D)};
static const Color RED = rgb(0xF0, 0x55, 0x55), WHITE = rgb(255, 255, 255), BLACK = rgb(0, 0, 0), PAPER = rgb(0xFF, 0xE0, 0x82), INK = rgb(0x3A, 0x2F, 0x08);
static int s_slide;
static float s_slideAt;
static void theme(const Prefs& p)
{
    const Color a = ACCENTS[p.accent % 5];
    if (p.light) {
        T = {rgb(0xF3, 0xF7, 0xFB), rgb(0xFD, 0xFE, 0xFF), rgb(0xEF, 0xF2, 0xF6), rgb(0xDF, 0xE5, 0xED), rgb(0xDD, 0xE3, 0xEB), rgb(0x15, 0x1B, 0x26), rgb(0x59, 0x64, 0x76), mix(a, BLACK, 0.3f), WHITE, 0, 0, 0, true};
        T.soft = mix(WHITE, a, 0.24f);
        T.glow1 = mix(T.bg, a, 0.34f);
        T.glow2 = mix(T.bg, mix(a, rgb(0x80, 0x90, 0xFF), 0.5f), 0.22f);
    } else {
        T = {rgb(0x0C, 0x10, 0x13), rgb(0x38, 0x38, 0x3D), rgb(0x4A, 0x4A, 0x50), rgb(0x5B, 0x5B, 0x62), rgb(0x54, 0x54, 0x5A), rgb(0xFA, 0xFA, 0xFC), rgb(0xBC, 0xBD, 0xC4), a, rgb(0x06, 0x14, 0x20), 0, 0, 0, false};
        T.soft = mix(rgb(0x2C, 0x33, 0x4C), a, 0.2f);
        T.glow1 = mix(rgb(0x0A, 0x2C, 0x40), a, 0.10f);
        T.glow2 = mix(rgb(0x0A, 0x24, 0x40), a, 0.08f);
    }
    const float g = s_slide == 5 ? s_slideAt : p.glass / 100.0f;  // le réglage se voit pendant qu'on le déplace
    T.solid = T.card2;
    T.glow3 = T.bg;
    if (p.backdrop == 1) {  // fond vif : trois teintes voisines de la couleur choisie
        const Color violet = rgb(0x7A, 0x4C, 0xFF), rose = rgb(0xE8, 0x4C, 0xC8), k = p.light ? WHITE : BLACK;
        T.glow1 = mix(k, a, p.light ? 0.42f : 0.42f);
        T.glow2 = mix(k, violet, p.light ? 0.28f : 0.36f);
        T.glow3 = mix(k, rose, p.light ? 0.24f : 0.28f);
    } else if (p.backdrop == 2) T.glow1 = T.glow2 = T.bg;
    T.glass = g > 0.02f;
    T.pane = alpha(T.light ? rgb(0xFC, 0xFD, 0xFF) : rgb(0x26, 0x28, 0x30), (int)(238 - (T.light ? 150 : 176) * g));
    if (!T.glass) return;
    // Sur du verre, les surfaces sont des voiles clairs (ou sombres) posés dessus.
    const Color veil = T.light ? rgb(0x18, 0x30, 0x58) : WHITE;
    T.card = alpha(veil, T.light ? 15 : 24);
    T.card2 = alpha(veil, T.light ? 30 : 46);
    T.line = alpha(veil, T.light ? 16 : 26);
    T.soft = alpha(p.light ? mix(a, BLACK, 0.1f) : a, p.light ? 62 : 88);
}
static Color hex(unsigned c) { return rgb(c >> 16 & 255, c >> 8 & 255, c & 255); }

// ---------------------------------------------------------------- Texte
constexpr float MID[] = {8.6f, 10.7f, 14, 20.5f, 38.4f};  // du haut de la ligne au milieu des majuscules
// s_raw : contenu (noms, notes, paroles, réponses), jamais traduit.
static bool s_raw = false;
struct Raw {
    bool was = s_raw;
    Raw() { s_raw = true; }
    ~Raw() { s_raw = was; }
};
static std::unordered_map<std::string, std::string> s_said;
static std::string L(const std::string& s)
{
    if (s_raw || !lang::current()) return s;
    bool letters = false;
    for (unsigned char c : s) letters = letters || (c >= 'A' && c <= 'z') || c >= 0xC3;
    if (!letters) return s;
    auto it = s_said.find(s);
    if (it != s_said.end()) return it->second;
    if (s_said.size() > 900) s_said.clear();
    return s_said[s] = lang::tr(s);
}
static float wid(const std::string& s, Font f) { return width(L(s), f); }
static void label0(const std::string& s, float x, float cy, Font f, Color c, Align a = Left) { text(s, x, cy - MID[f], f, c, a); }
static void label(const std::string& s, float x, float cy, Font f, Color c, Align a = Left) { label0(L(s), x, cy, f, c, a); }
static std::string cut(std::string s)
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
    static std::unordered_map<std::string, std::string> cache;
    const std::string key = in + "\n" + std::to_string((int)w) + "/" + std::to_string(f);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    std::string s = in;
    while (!s.empty() && wid(s + "…", f) > w) s = cut(s);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    if (cache.size() > 800) cache.clear();
    return cache[key] = s + "…";
}
typedef std::vector<std::string> Lines;
static std::string fit0(const std::string& s, float w, Font f)
{
    Raw raw;
    return fit(s, w, f);
}
static const Lines& wrap(const std::string& fr, float maxW, Font f)
{
    const std::string s = L(fr);
    Raw raw;
    static std::unordered_map<std::string, Lines> cache;
    const std::string key = s + "\n" + std::to_string((int)maxW) + "/" + std::to_string(f);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    Lines out;
    std::string line, word;
    auto flush = [&]() {
        if (word.empty()) return;
        std::string c = line.empty() ? word : line + " " + word;
        if (wid(c, f) > maxW && !line.empty()) {
            out.push_back(line);
            c = word;
        }
        while (wid(c, f) > maxW && c.size() > 4) {
            std::string a = c;
            while (a.size() > 4 && wid(a, f) > maxW) a = cut(a);
            out.push_back(a);
            c.erase(0, a.size());
        }
        line = c;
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
    if (cache.size() > 800) cache.clear();
    return cache[key] = out;
}
// Texte sur plusieurs lignes ; rend la hauteur. most : nombre maximal de lignes.
static float para(const std::string& s, float x, float y, float w, Font f, Color c, float step, int most = 1000, bool draw = true)
{
    const Lines l = wrap(s, w, f);
    const int n = std::min((int)l.size(), most);
    for (int i = 0; draw && i < n; i++) text(i == most - 1 && (int)l.size() > most ? fit(l[i] + " " + l[i + 1], w, f) : l[i], x, y + i * step, f, c);
    return n * step;
}
static float para0(const std::string& s, float x, float y, float w, Font f, Color c, float step, int most = 1000, bool draw = true)
{
    Raw raw;
    return para(s, x, y, w, f, c, step, most, draw);
}
static std::string clockText(long long ms, bool up = false)
{
    const long long s = ms > 0 ? (ms + (up ? 0 : 999)) / 1000 : 0;
    char b[32];
    if (s >= 3600) snprintf(b, sizeof(b), "%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
    else snprintf(b, sizeof(b), "%lld:%02lld", s / 60, s % 60);
    return b;
}

// ---------------------------------------------------------------- Souris, zones cliquables, défilement
struct Rect {
    float x, y, w, h;
    bool in(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    Rect less(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
};
static Rect cross(const Rect& a, const Rect& b)
{
    const float x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(0.0f, std::min(a.x + a.w, b.x + b.w) - x), std::max(0.0f, std::min(a.y + a.h, b.y + b.h) - y)};
}
typedef std::function<void(Action&)> Fn;
typedef std::function<void(float x, float y, bool done, Action&)> Drag;
struct Hit {
    Rect r;
    Fn fn;
    Drag drag;
    bool now = false, right = false;
};
struct Scroll { float at = 0, to = 0, max = 0; bool end = false; };
struct Area { Rect r; Scroll* s; std::function<void(int)> turn; };
static std::vector<Hit> s_hits;    // zones de la dernière image
static std::vector<Area> s_areas;
static std::map<int, Scroll> s_scrolls;
static std::vector<Rect> s_clips;
static Hit s_press;                // élément tenu enfoncé
static bool s_pressed = false, s_blocked = false, s_anim = false;
static float s_mx = -1, s_my = -1;
static window::Cursor s_cursor;
static long long s_now = 0;        // ms
static float s_t = 0;              // secondes, pour les animations
static float W, H;

static Rect zone() { return s_clips.empty() ? Rect{0, 0, W, H} : s_clips.back(); }
static void push(const Rect& r)
{
    const Rect c = cross(zone(), r);
    s_clips.push_back(c);
    clip(c.x, c.y, c.w, c.h);
}
static void pop()
{
    s_clips.pop_back();
    const Rect c = zone();
    clip(c.x, c.y, c.w, c.h);
}
static bool seen(float y, float h) { const Rect z = zone(); return y + h > z.y && y < z.y + z.h; }
static bool over(const Rect& r) { return !s_blocked && r.in(s_mx, s_my) && zone().in(s_mx, s_my); }
static bool hit(const Rect& r, Fn fn, bool now = false)  // rend vrai si la souris est dessus
{
    if (s_blocked) return false;
    Hit h;
    h.r = cross(r, zone());
    h.fn = std::move(fn);
    h.now = now;
    if (h.r.w > 0 && h.r.h > 0) s_hits.push_back(h);
    const bool on = over(r);
    if (on) s_cursor = window::Hand;
    return on;
}
static void rightHit(const Rect& r, Fn fn)
{
    if (s_blocked) return;
    Hit h;
    h.r = cross(r, zone());
    h.fn = std::move(fn);
    h.right = true;
    s_hits.push_back(h);
}
static bool dragHit(const Rect& r, Drag d)
{
    if (s_blocked) return false;
    Hit h;
    h.r = cross(r, zone());
    h.drag = std::move(d);
    s_hits.push_back(h);
    const bool on = over(r);
    if (on) s_cursor = window::Hand;
    return on;
}
static Fn act(Action::Kind k, int arg = 0, const std::string& t = "") { return [=](Action& a) { a.kind = k; a.arg = arg; a.text = t; }; }

constexpr float PAD = 20;
static Page s_page = Home;
static int s_music = 0;            // 0 : radios, 1 : mes MP3, 2 : chercher une radio
static void open(Page p)
{
    if (p != s_page) s_scrolls.erase(p);
    s_page = p;
}
static Fn go(Page p) { return [=](Action&) { open(p); }; }

static float scrollBegin(int id, const Rect& r)
{
    Scroll& s = s_scrolls[id];
    if (s.end) s.to = s.max;
    s.to = std::min(s.max, std::max(0.0f, s.to));
    const float d = s.to - s.at;
    if (std::fabs(d) < 0.6f) s.at = s.to;
    else {
        s.at += d * 0.3f;
        s_anim = true;
    }
    push(r);
    if (!s_blocked) s_areas.push_back({cross(r, zone()), &s, nullptr});
    return r.y - std::floor(s.at + 0.5f);
}
static void scrollEnd(int id, const Rect& r, float bottom)
{
    Scroll& s = s_scrolls[id];
    s.max = std::max(0.0f, bottom - (r.y - std::floor(s.at + 0.5f)) - r.h);
    if (s.max > 0 && r.h > 40) {
        const float h = std::max(36.0f, r.h * r.h / (r.h + s.max)), y = r.y + (r.h - h) * std::min(1.0f, s.at / s.max);
        const Rect bar = {r.x + r.w - 12, y, 12, h};
        static float grab;
        Scroll* p = &s;
        const bool on = dragHit(bar, [=](float, float my, bool, Action&) {
            if (grab < 0) grab = my - y;
            p->end = false;
            p->at = p->to = std::min(p->max, std::max(0.0f, (my - grab - r.y) / (r.h - h) * p->max));
        });
        if (!s_pressed) grab = -1;
        round(r.x + r.w - (on ? 9 : 7), y + 3, on ? 6 : 4, h - 6, 3, on ? T.sub : T.card2);
    }
    pop();
}

// ---------------------------------------------------------------- Petits éléments
static void panel(const Rect& r, float rad, Color fill, bool line = true)
{
    if (line && T.glass) {
        round(r.x, r.y, r.w, r.h, rad, fill);
        stroke(r.x, r.y, r.w, r.h, rad, 1, T.line);
    } else if (line) {
        round(r.x, r.y, r.w, r.h, rad, T.line);
        const Rect i = r.less(1);
        round(i.x, i.y, i.w, i.h, rad - 1, fill);
    } else round(r.x, r.y, r.w, r.h, rad, fill);
}
static Color lift(Color c, bool on) { return on ? mix(c, T.light ? T.accent : T.text, 0.07f) : c; }
static bool cardButton(const Rect& r, Fn fn, float rad = 14)  // carte cliquable
{
    const bool on = hit(r, std::move(fn));
    round(r.x, r.y, r.w, r.h, rad + 2, on ? T.card2 : T.card);
    return on;
}
enum Style { Primary, Normal, Ghost, Danger };
static float buttonW(const std::string& s, int ico) { return wid(s, Body) + 32 + (ico ? 24 : 0); }
static void button(const Rect& r, const std::string& s, int ico, Style st, Fn fn)
{
    const bool on = hit(r, std::move(fn));
    const Color c = st == Primary ? T.accent : st == Danger ? RED : st == Ghost ? (on ? T.card2 : 0) : T.card2, ink = st == Primary ? T.onAccent : st == Danger ? WHITE : T.text;
    if (c >> 24) round(r.x, r.y, r.w, r.h, r.h / 2, on && st != Ghost ? mix(c, st == Normal ? T.text : T.light ? BLACK : WHITE, 0.12f) : c);
    const std::string t = fit(s, r.w - (ico ? 40 : 16), Body);
    const float w = wid(t, Body) + (ico ? 26 : 0), x = r.x + (r.w - w) / 2;
    if (ico) icon(ico, x + 9, r.y + r.h / 2, 20, ink);
    label(t, x + (ico ? 26 : 0), r.y + r.h / 2, Body, ink);
}
static void iconButton(float cx, float cy, float r, int ico, int size, Color ink, Fn fn, Color fill = 0)
{
    const bool on = hit({cx - r, cy - r, 2 * r, 2 * r}, std::move(fn));
    if (fill >> 24) disc(cx, cy, r, on ? mix(fill, T.light ? BLACK : WHITE, 0.12f) : fill);
    else if (on) disc(cx, cy, r, T.card2);
    icon(ico, cx, cy, size, ink);
}
static float s_move = 0;           // 1 au début d'une ouverture, puis 0 : décalage des panneaux
static std::map<std::string, float> s_knobs;
static void toggle(float x, float cy, bool on, bool hot = false, const std::string& id = "")
{
    float k = on;
    if (!id.empty()) {  // le bouton glisse
        auto it = s_knobs.emplace(id, on).first;
        it->second += (k - it->second) * 0.3f;
        if (std::fabs(k - it->second) < 0.02f) it->second = k;
        else s_anim = true;
        k = it->second;
        const Color off = hot ? mix(T.card2, T.sub, 0.3f) : T.card2, lit = hot ? mix(T.accent, WHITE, 0.15f) : T.accent;
        round(x, cy - 12, 44, 24, 12, mix(off, lit, k));
        disc(x + 12 + 20 * k, cy, 8.5f, mix(T.sub, T.onAccent, k));
        return;
    }
    round(x, cy - 12, 44, 24, 12, on ? (hot ? mix(T.accent, WHITE, 0.15f) : T.accent) : hot ? mix(T.card2, T.sub, 0.3f) : T.card2);
    disc(x + (on ? 32 : 12), cy, 8.5f, on ? T.onAccent : T.sub);
}
static float slider(int id, const Rect& r, float v, std::function<void(float, Action&)> done, bool live = true)
{
    if (live) {
        const bool on = dragHit({r.x - 6, r.y, r.w + 12, r.h}, [=](float mx, float, bool end, Action& a) {
            s_slide = end ? 0 : id;
            s_slideAt = std::min(1.0f, std::max(0.0f, (mx - r.x) / r.w));
            if (end) done(s_slideAt, a);
        });
        if (s_slide == id) v = s_slideAt;
        const float cy = r.y + r.h / 2;
        round(r.x, cy - 2.5f, r.w, 5, 2.5f, T.card2);
        if (v > 0) round(r.x, cy - 2.5f, std::max(5.0f, r.w * v), 5, 2.5f, T.accent);
        if (on || s_slide == id) disc(r.x + r.w * v, cy, 7.5f, T.accent), disc(r.x + r.w * v, cy, 3.5f, T.onAccent);
        return v;
    }
    round(r.x, r.y + r.h / 2 - 2.5f, r.w, 5, 2.5f, T.card2);
    if (v > 0) round(r.x, r.y + r.h / 2 - 2.5f, std::max(5.0f, r.w * v), 5, 2.5f, T.accent);
    return v;
}
static float segments(float x, float y, const std::vector<std::string>& names, int sel, std::function<Fn(int)> fn)
{
    float w = 8;
    for (auto& n : names) w += wid(n, Body) + 28;
    round(x, y, w, 38, 12, T.card2);
    float at = x + 4;
    for (size_t i = 0; i < names.size(); i++) {
        const float iw = wid(names[i], Body) + 28;
        const bool on = hit({at, y + 4, iw, 30}, fn(i));
        if ((int)i == sel) round(at, y + 4, iw, 30, 9, T.light ? WHITE : T.accent);
        label(names[i], at + iw / 2, y + 19, Body, (int)i == sel ? (T.light ? T.text : T.onAccent) : on ? T.text : T.sub, Center);
        at += iw;
    }
    return w;
}
static unsigned hash(const std::string& s)
{
    unsigned h = 7;
    for (unsigned char c : s) h = h * 31 + c;
    return h ^ h >> 11;
}
static const Color TINTS[][2] = {{rgb(0x3B, 0x82, 0xF6), rgb(0x1E, 0x40, 0xAF)}, {rgb(0xA7, 0x6B, 0xF5), rgb(0x5B, 0x21, 0xB6)}, {rgb(0xF4, 0x72, 0x9A), rgb(0x9D, 0x17, 0x4D)}, {rgb(0x34, 0xC7, 0x8A), rgb(0x06, 0x5F, 0x46)},
                                 {rgb(0xF9, 0xA0, 0x3F), rgb(0x9A, 0x4A, 0x10)}, {rgb(0x2D, 0xBE, 0xD6), rgb(0x15, 0x5E, 0x75)}, {rgb(0xEF, 0x6A, 0x5E), rgb(0x8E, 0x24, 0x24)}, {rgb(0x64, 0x74, 0x9B), rgb(0x2C, 0x37, 0x55)}};
static void tint(const Rect& r, float rad, const std::string& s, int i = -1) { const auto& c = TINTS[i >= 0 ? (i * 5 + 4) % 8 : hash(s) % 8]; roundGrad(r.x, r.y, r.w, r.h, rad, c[0], c[1]); }
static void avatar(const ProfileRow& p, float cx, float cy, float r)
{
    if (p.pic) return imageIn(p.pic, cx - r, cy - r, 2 * r, 2 * r, r, true);
    tint({cx - r, cy - r, 2 * r, 2 * r}, r, p.name);
    std::string i = p.name.empty() ? "?" : p.name.substr(0, (unsigned char)p.name[0] >= 0xC0 ? 2 : 1);
    if (i.size() == 1 && i[0] >= 'a' && i[0] <= 'z') i[0] -= 32;
    label(i, cx, cy, r > 40 ? Clock : r > 24 ? Big : r > 17 ? Title : Body, WHITE, Center);
}
static void primeTag(int prime, float cx, float cy)  // simple indication : pastille verte si l'abonnement est actif
{
    const char* t = prime == 1 ? "Prime actif" : prime == 0 ? "Sans Prime" : "Prime : inconnu";
    const float w = wid(t, Small) + 30, x = cx - w / 2;
    round(x, cy - 11, w, 22, 11, prime == 1 ? rgb(0x14, 0x6E, 0xB4) : T.card2);
    disc(x + 13, cy, 4, prime == 1 ? rgb(0x45, 0xD0, 0x8A) : T.sub);
    label(t, x + 22, cy, Small, prime == 1 ? WHITE : T.sub);
}
static void ring(float cx, float cy, float r, float t)  // l'anneau de l'application
{
    if (t > 0.02f) disc(cx, cy, r * 0.62f, alpha(T.accent, (int)std::min(255.0f, 40 + 300 * t)));
    arc(cx, cy, r, r * 0.3f, 1, T.accent);
}
static void sheet(const Rect& r, float rad)  // fenêtre au-dessus du reste : verre plus dense, pour rester lisible
{
    if (!T.glass) return panel(r, rad, T.card);
    frosted(r.x, r.y, r.w, r.h, rad, alpha(T.pane, std::max(T.light ? 190u : 165u, T.pane >> 24)), T.light);
}
static void glass(const Rect& r, float rad)  // surface flottante, posée sur le fond flou
{
    if (T.glass) return frosted(r.x, r.y, r.w, r.h, rad, T.pane, T.light);
    round(r.x, r.y, r.w, r.h, rad, T.light ? rgb(0x20, 0x40, 0x60, 26) : rgb(255, 255, 255, 30));
    const Rect i = r.less(1);
    round(i.x, i.y, i.w, i.h, rad - 1, alpha(T.side, T.light ? 238 : 236));
}
static bool pill(const Rect& r, const std::string& s, int ico, Fn fn, bool on = false)  // petit bouton arrondi avec icône
{
    const bool hot = hit(r, std::move(fn));
    if (on) round(r.x, r.y, r.w, r.h, r.h / 2, T.accent);
    else {
        round(r.x, r.y, r.w, r.h, r.h / 2, T.line);
        round(r.x + 1, r.y + 1, r.w - 2, r.h - 2, r.h / 2 - 1, hot ? T.card2 : T.card);
    }
    if (ico) icon(ico, r.x + 22, r.y + r.h / 2, 20, on ? T.onAccent : T.text);
    label(fit(s, r.w - (ico ? 46 : 26), Body), r.x + (ico ? 38 : 16), r.y + r.h / 2, Body, on ? T.onAccent : T.text);
    return hot;
}
static float pillW(const std::string& s, int ico) { return wid(s, Body) + (ico ? 56 : 32); }
static void shadow(const Rect& r, float rad)
{
    for (int i = 6; i > 0; i--) round(r.x - i * 3, r.y - i * 3 + 6, r.w + i * 6, r.h + i * 6, rad + i * 3, rgb(0, 0, 0, T.light ? 7 : 20));
}
static void nothing(const Rect& r, int ico, const std::string& title, const std::string& help)
{
    const float cx = r.x + r.w / 2, w = std::min(440.0f, r.w - 40);
    float y = r.y + std::max(20.0f, r.h / 2 - 90);
    disc(cx, y + 34, 34, T.soft);
    icon(ico, cx, y + 34, 32, T.accent);
    y += 84;
    if (!title.empty()) {
        label(title, cx, y + 10, Title, T.text, Center);
        y += 32;
    }
    for (auto& l : wrap(help, w, Body)) {
        text(l, cx, y, Body, T.sub, Center);
        y += 22;
    }
}
static void dots(float x, float cy, Color c)
{
    for (int i = 0; i < 3; i++) disc(x + i * 13, cy - 4 * std::max(0.0f, std::sin(s_t * 7 - i * 0.8f)), 3.5f, c);
    s_anim = true;
}
static int columns(float w, float least, float gap, float& cw)
{
    const int n = std::max(1, (int)((w + gap) / (least + gap)));
    cw = std::floor((w - (n - 1) * gap) / n);
    return n;
}

// ---------------------------------------------------------------- Vignettes, demandées quand on les voit
struct Thumb { std::string url; int id = 0; long long used = 0; };
static std::map<int, Thumb> s_thumbs;
void picture(int slot, const Picture& p)
{
    auto it = s_thumbs.find(slot);
    if (it != s_thumbs.end() && !it->second.id) it->second.id = makeImage(p);
}
static int thumb(const std::string& url)
{
    if (url.empty()) return 0;
    for (auto& t : s_thumbs)
        if (t.second.url == url) {
            t.second.used = s_now;
            return t.second.id;
        }
    static int next = 1000;
    if (s_thumbs.size() >= 80) {
        auto old = s_thumbs.begin();
        for (auto it = s_thumbs.begin(); it != s_thumbs.end(); ++it)
            if (it->second.used < old->second.used) old = it;
        images::fetch(old->first, images::Source());
        freeImage(old->second.id);
        s_thumbs.erase(old);
    }
    images::Source s;
    s.url = url;
    s.w = 220;
    s.h = 160;
    s_thumbs[next] = {url, 0, s_now};
    images::fetch(next++, s);
    return 0;
}
static void cover(int id, const Rect& r, float rad, const std::string& name, int ico, int i = -1)  // image, ou dégradé en attendant
{
    if (id) return imageIn(id, r.x, r.y, r.w, r.h, rad, true);
    tint(r, rad, name, i);
    icon(ico, r.x + r.w / 2, r.y + r.h / 2, (int)std::max(20.0f, std::min(48.0f, r.h * 0.4f)), rgb(255, 255, 255, 210));
}

// ---------------------------------------------------------------- Conversation
struct Message { Bubble::Who who; std::string text; long long at; std::string image = {}, title = {}; };  // image : photo de la fiche reçue avec la réponse
static std::deque<Message> s_log;
static std::string s_toast;
static long long s_toastUntil = 0;
static bool s_toastBad = false, s_toastAlways = false;  // toujours : même si la conversation est visible
constexpr const char* VOICE = "(message vocal)";
static bool s_center = true;        // la conversation est visible à côté du panneau
constexpr int CHAT = 100, PANEL = 101, LEFT = 103;

void add(Bubble::Who who, const std::string& t)
{
    if (t.find_first_not_of(" \n") == std::string::npos) return;
    s_log.push_back({who, t, platform::nowMs()});
    if (s_log.size() > 120) s_log.pop_front();
    s_scrolls[CHAT].end = true;
    if (who == Bubble::Alexa && !window::focused()) window::notify("Alexa", t);
    if (!s_center && who != Bubble::Me) {  // on n'est pas sur la conversation : petit message en bas
        s_toast = t;
        s_toastUntil = platform::nowMs() + (who == Bubble::Alexa ? 9000 : 4500);
        s_toastBad = who == Bubble::Info;
        s_toastAlways = false;
    }
}
void recent(std::vector<Bubble>& out, size_t max)
{
    for (size_t i = s_log.size() > max ? s_log.size() - max : 0; i < s_log.size(); i++) out.push_back({s_log[i].who, s_log[i].text});
}
void heard(const std::string& t)
{
    for (size_t i = s_log.size(); i-- > 0;)
        if (s_log[i].who == Bubble::Me) {
            if (s_log[i].text == VOICE) s_log[i].text = t;
            break;
        }
}
void scrollTop(float dy)
{
    Scroll& s = s_scrolls[s_center ? CHAT : (int)s_page];
    s.end = false;
    s.to -= dy * 3;
}
void languageChanged() { s_said.clear(); }
void cardShown() { s_scrolls.erase(PANEL); }
void setPage(Page p)
{
    if (p == Home && s_center) return;  // la conversation est déjà visible : le panneau reste ouvert
    open(p);
}
void showPlayer() {}
void nextTab(int) {}
Page page() { return s_page; }
bool back()
{
    const Page to = s_page == HomePage ? House : s_page == Devices ? SettingsPage : s_page == SkillPage ? Skills : s_page == RecipePage ? Recipes : Home;
    if (s_page == Home) return false;
    s_page = to;
    return true;
}
void wheel(const View&, float dy)
{
    for (size_t i = s_areas.size(); i-- > 0;)
        if (s_areas[i].r.in(s_mx, s_my)) {
            if (s_areas[i].turn) s_areas[i].turn(dy < 0 ? 1 : -1);
            else if (s_areas[i].s->max <= 0) continue;
            else {
                Scroll& s = *s_areas[i].s;
                s.end = false;
                s.to = std::min(s.max, std::max(0.0f, s.to + dy));
                if (&s == &s_scrolls[CHAT] && s.to >= s.max) s.end = true;
            }
            return;
        }
}

// ---------------------------------------------------------------- Champ de saisie
static window::Edit s_say;
static void field(window::Edit& e, const Rect& r, const std::string& hint, bool focus)
{
    const float cy = r.y + r.h / 2;
    push(r);
    const float at = wid(e.text.substr(0, e.caret), Body), off = std::max(0.0f, at - r.w + 6);
    if (e.text.empty()) label(fit(hint, r.w, Body), r.x + 1, cy, Body, T.sub);
    else {
        const size_t a = std::min(e.caret, e.anchor), b = std::max(e.caret, e.anchor);
        if (a != b) rect(r.x - off + wid(e.text.substr(0, a), Body), cy - 11, wid(e.text.substr(a, b - a), Body), 22, alpha(T.accent, 90));
        label(e.text, r.x - off, cy, Body, T.text);
    }
    if (focus && s_now / 530 % 2 == 0) rect(r.x - off + at, cy - 10, 1.6f, 20, T.accent);
    pop();
    window::Edit* p = &e;
    auto find = [=](float mx) {
        size_t best = 0;
        float d = 1e9f;
        for (size_t i = 0; i <= p->text.size(); i++) {
            if (i < p->text.size() && (p->text[i] & 0xC0) == 0x80) continue;
            const float k = std::fabs(r.x - off + wid(p->text.substr(0, i), Body) - mx);
            if (k < d) {
                d = k;
                best = i;
            }
        }
        return best;
    };
    static bool started;
    if (dragHit(r, [=](float mx, float, bool, Action&) {
            p->caret = find(mx);
            if (!started) p->anchor = p->caret;
            started = true;
        }))
        s_cursor = window::Beam;
    if (!s_pressed) started = false;
}
// La photo d'une fiche rejoint la dernière réponse d'Alexa : elle reste visible quand on ferme la fiche.
static void keepPicture(const View& v)
{
    static std::string last;
    const std::string url = v.card ? v.card->image : "";
    if (url == last) return;
    last = url;
    if (url.compare(0, 4, "http") != 0 || s_page == News || s_page == SettingsPage || s_page == Calendar) return;
    for (size_t i = s_log.size(); i-- > 0 && s_log.size() - i < 4;)
        if (s_log[i].who == Bubble::Alexa) {
            s_log[i].image = url;
            s_log[i].title = v.card->title;
            s_scrolls[CHAT].end = true;
            return;
        }
}
static std::deque<float> s_levels;
// ---------------------------------------------------------------- Animation de la voix
static float s_fx;
static float s_orbY = 0;                // centre de l'orbe, choisi par l'accueil
static float s_amp = 0;       // présence (0 à 1) et niveau, lissés
static long long s_demo = 0;            // aperçu depuis les réglages
static void palette(const Prefs& p, Color c[5])
{
    const Color a = ACCENTS[p.accent % 5];
    c[0] = a;
    c[1] = mix(a, rgb(0x6A, 0x5C, 0xFF), 0.75f);
    c[2] = rgb(0xC0, 0x5C, 0xFF);
    c[3] = rgb(0xFF, 0x5F, 0xA2);
    c[4] = rgb(0x4F, 0xE3, 0xFF);
}
static Prefs s_prefs;
static void feel(const View& v)  // suit la voix en douceur
{
    static long long last = 0;
    const float dt = std::min(0.1f, (s_now - last) / 1000.0f);
    last = s_now;
    s_prefs = v.prefs;
    const bool demo = s_now < s_demo, on = v.recording || v.speaking || (v.busy && v.linked && !v.linking) || demo;
    s_fx += ((on ? 1 : 0) - s_fx) * std::min(1.0f, dt * 5);
    if (!on && s_fx < 0.01f) s_fx = 0;
    const float talk = 0.42f + 0.3f * std::sin(s_t * 6.1f) * std::sin(s_t * 2.3f) + 0.16f * std::sin(s_t * 11.7f);
    const float want = v.recording ? std::min(1.0f, 0.12f + v.level * 2.6f) : v.speaking || demo ? talk : 0.16f;
    s_amp += (want - s_amp) * std::min(1.0f, dt * (want > s_amp ? 16 : 7));
    if (s_fx > 0) s_anim = true;
}
// Onde lumineuse : un ruban clair, une seconde ligne plus foncée, des fils très fins et quelques particules.
static void wave(float cx, float cy, float w)
{
    static const float K[4][6] = {{7.0f, 2.3f, 0, 12.4f, -1.5f, 1}, {5.6f, -1.9f, 1.4f, 10.2f, 1.3f, 0}, {8.6f, 1.7f, 2.2f, 14.5f, -2.0f, 0}, {6.4f, -1.3f, 3.6f, 11.6f, 1.8f, 2}};
    const float A = (4 + 42 * s_amp) * s_fx, x0 = cx - w / 2;
    const Color a = ACCENTS[s_prefs.accent % 5], deep = mix(a, rgb(0x18, 0x22, 0xF0), 0.6f), core = T.light ? a : mix(a, WHITE, 0.58f);
    const int n = std::max(2, (int)(w * scale()));
    std::vector<float> y(n), p(n);
    for (int k = 3; k >= 0; k--) {
        for (int i = 0; i < n; i++) {
            const float u = (float)i / n, env = std::sin(u * 3.14159f);
            y[i] = cy + A * (k > 1 ? 1.25f : 1) * env * std::sqrt(env) * (0.62f * std::sin(u * K[k][0] + s_t * K[k][1] + K[k][2]) + 0.38f * std::sin(u * K[k][3] + s_t * K[k][4] + K[k][5]));
            p[i] = std::min(1.0f, env * 1.7f) * s_fx;
        }
        if (k > 1) ribbon(x0, y, p, 1.1f, 0, alpha(a, 120), 0, !T.light);
        else if (k == 1) ribbon(x0, y, p, 3.4f, 9, deep, alpha(deep, 130), !T.light);
        else ribbon(x0, y, p, 6.5f, 17, core, alpha(a, 175), !T.light);
    }
    for (int i = 0; i < 26; i++) {  // particules qui montent et s'éteignent
        const float q = std::sin(i * 12.99f) * 43758.5f, z = q - std::floor(q), life = s_t * (0.07f + 0.10f * z) + i * 0.37f, l = life - std::floor(life);
        const float px_ = x0 + w * (0.12f + 0.76f * std::fmod(z * 7.3f + i * 0.13f, 1.0f)), py = cy - 6 - l * 58 - 12 * z, k = std::sin(l * 3.14159f) * s_fx * (0.35f + 0.65f * s_amp);
        pool(px_, py, 5 + 4 * z, alpha(a, (int)(120 * k)));
        disc(px_, py, 0.7f + 0.8f * z, alpha(core, (int)(235 * k)));
    }
}
static void voiceFx(const View& v, const Rect& box)  // onde ou orbe, juste au-dessus du champ
{
    if (s_fx <= 0 || v.prefs.voice == 2) return;
    Color c[5];
    palette(v.prefs, c);
    if (box.w <= 0) return;
    if (v.prefs.voice == 0) wave(box.x + box.w / 2, s_orbY, std::min(560.0f, box.w * 0.94f));
    else {
        const float r = 58 + 10 * s_amp, cx = box.x + box.w / 2, cy = s_orbY;
        pool(cx, cy, 200, alpha(T.bg, (int)((T.light ? 120 : 170) * s_fx)));
        orb(cx, cy, r * (0.6f + 0.4f * s_fx), s_t * (v.busy && !v.speaking ? 2.2f : 1.4f), s_amp, c, s_fx);
    }
}
static Rect s_box;  // place du champ, pour l'orbe
static void composer(const View& v, const Rect& r, bool big)
{
    const float R = r.h / 2, mic = r.h - (big ? 16 : 8), mx = r.x + r.w - r.h / 2, my = r.y + r.h / 2;
    if (big) s_box = r;
    const bool stop = v.speaking || v.ringing, live = v.recording || v.speaking || v.busy;
    if (big && live && v.prefs.voice == 2) {  // halo pendant l'écoute et la réponse
        const float k = v.recording ? std::min(1.0f, v.level * 2.5f) : 0.5f + 0.5f * std::sin(s_t * 4);
        for (int i = 5; i > 0; i--) round(r.x - i * 3, r.y - i * 3, r.w + i * 6, r.h + i * 6, R + i * 3, alpha(v.recording ? RED : T.accent, (int)(8 + 14 * k)));
    }
    const bool fluid = v.prefs.voice != 2 || !big;
    const Color rim = v.recording && !fluid ? RED : over(r) || !s_say.text.empty() || v.recording ? T.accent : T.card2;
    if (T.glass) {
        if (big) glass(r, R);
        else round(r.x, r.y, r.w, r.h, R, T.card);
        if (rim == T.accent || rim == RED) stroke(r.x, r.y, r.w, r.h, R, 1.4f, rim);
    } else {
        round(r.x, r.y, r.w, r.h, R, rim);
        round(r.x + 1.3f, r.y + 1.3f, r.w - 2.6f, r.h - 2.6f, R - 1.3f, T.side);
    }
    const float left = big ? 58 : 18;
    if (big) ring(r.x + 33, my, 11, v.busy || v.speaking ? 0.3f + 0.3f * std::sin(s_t * 5) : 0);
    const Rect in = {r.x + left, r.y + 4, r.w - r.h - left - 8, r.h - 8};
    if (v.recording && s_say.text.empty()) {
        const std::string s = big ? "Je t'écoute…" : "";
        label(s, in.x, my, Body, T.text);
        const float x0 = big && v.prefs.voice != 2 ? in.x + in.w : in.x + (big ? wid(s, Body) + 20 : 0);
        const int n = (int)((in.x + in.w - x0) / 6);
        for (int i = 0; i < n; i++) {
            const int k = (int)s_levels.size() - n + i;
            const float h = std::max(3.0f, std::min(1.0f, (k >= 0 ? s_levels[k] : 0) * 2.5f) * (r.h - 24));
            round(x0 + i * 6, my - h / 2, 3, h, 1.5f, i > n - 4 ? RED : T.sub);
        }
    } else field(s_say, in, v.recording ? "Je t'écoute…" : big && v.busy && v.linked ? v.status : !v.linked ? "Relie ton compte pour parler à Alexa" : v.dialog ? "Ta réponse…" : big && r.w > 480 ? "Écris à Alexa, ou maintiens Espace pour parler" : "Demander à Alexa", (big && !v.busy) || !s_say.text.empty());
    if (!s_say.text.empty())
        iconButton(mx, my, mic / 2, 0xe5d8, big ? 24 : 20, T.onAccent, [](Action& a) { a.kind = Action::Say; a.text = s_say.text; s_say.set(""); }, T.accent);
    else {
        iconButton(mx, my, mic / 2, stop ? I_STOP : v.recording ? 0xe5d8 : I_MIC, big ? 24 : 20, v.recording || stop ? WHITE : v.linked ? T.onAccent : T.sub, nullptr, v.recording || stop ? RED : v.linked ? T.accent : T.card2);
        hit({mx - mic / 2, my - mic / 2, mic, mic}, act(stop ? Action::StopSound : Action::MicDown), true);
    }
}

// ---------------------------------------------------------------- Menu
static Page menuOf(Page p) { return p == HomePage ? House : p == Items ? Lists : p == SkillPage ? Skills : p == RecipePage ? Recipes : p == Devices ? SettingsPage : p; }

static bool s_apps = false;        // page More : le reste des pages, sinon « Aujourd'hui »
#ifdef HOST_TEST
constexpr long long REST = 4000;
#else
constexpr long long REST = 60000;
#endif
static std::string s_tip;          // nom de l'icône survolée
static float s_tipX, s_tipY;
static void tip(const Rect& r, const std::string& s)
{
    if (!over(r)) return;
    s_tip = s;
    s_tipX = r.x + r.w + 12;
    s_tipY = r.y + r.h / 2;
}
static Fn openMenu(Page p, bool apps)
{
    return [=](Action& a) {
        if (p == s_page && (p != More || apps == s_apps)) {  // deuxième clic : referme le panneau
            if (p == Home) s_log.clear();                     // sur l'accueil : nouvelle conversation
            else open(Home);
        } else open(p);
        s_apps = apps;
        a.kind = Action::CloseCard;  // la fiche ouverte ne concerne plus la page
    };
}
static void sidebar(const View& v, float body)  // barre d'icônes flottante
{
    static const struct { const char* name; int icon; Page page; bool apps; } BAR[] = {{"Accueil", I_HOME, Home, false}, {"Aujourd'hui", 0xe8df, More, false}, {"", 0, Home, false}, {"Maison", I_BULB, House, false}, {"Météo", I_SUN, Weather, false}, {"Minuteurs", I_TIMER, Timers, false}, {"Listes", I_LIST, Lists, false},
        {"Notes", I_NOTES, Notes, false}, {"Calendrier", I_CAL, Calendar, false}, {"", 0, Home, false}, {"Musique", I_NOTE, Music, false}, {"Actualités", I_NEWS, News, false}, {"Recettes", I_CHEF, Recipes, false}, {"Plus", 0xe5c3, More, true}};
    const float room = body - 150, step = std::max(29.0f, std::min(41.0f, std::floor((room - 38) / 12))), h = 12 * step + 38;
    const Rect r = {22, std::max(66.0f, std::floor((body - h) / 2)), 54, h};
    glass(r, 27);
    const Page now = menuOf(s_page);
    const bool rest = now == Sounds || now == Discover || now == Routines || now == Skills || (now == More && s_apps);
    static float mark = -1;  // pastille de l'icône choisie, qui glisse de l'une à l'autre
    float aim = -1, yy = r.y + 8;
    for (auto& b : BAR) {
        if (b.icon && (b.apps ? rest : b.page == now && !(now == More && s_apps))) aim = yy + step / 2;
        yy += b.icon ? step : 11;
    }
    if (aim < 0) mark = -1;
    else {
        mark = mark < 0 || std::fabs(aim - mark) < 0.5f ? aim : mark + (aim - mark) * 0.28f;
        if (mark != aim) s_anim = true;
        disc(r.x + r.w / 2, mark, std::min(18.0f, step / 2 - 1), T.soft);
    }
    float y = r.y + 8;
    for (auto& b : BAR) {
        if (!b.icon) {
            rect(r.x + 14, y + 5, r.w - 28, 1, T.card2);
            y += 11;
            continue;
        }
        const bool sel = b.apps ? rest : b.page == now && !(now == More && s_apps);
        const Rect c = {r.x + 5, y, r.w - 10, step};
        const bool on = hit(c, openMenu(b.page, b.apps));
        tip(c, b.name);
        const float cx = r.x + r.w / 2, cy = y + step / 2, d = std::min(18.0f, step / 2 - 1);
        if (on && !sel) disc(cx, cy, d, T.card2);
        icon(b.icon, cx, cy, 22, sel ? T.accent : T.text);
        if (b.page == Timers && !v.alerts.empty()) {
            disc(cx + 13, cy - 9, 7.5f, T.accent);
            label(std::to_string(v.alerts.size()), cx + 13, cy - 9, Small, T.onAccent, Center);
        }
        y += step;
    }
}
static void topBar(const View& v, float right)  // logo à gauche ; appareil, réglages et compte à droite
{
    ring(49, 36, 13, v.busy || v.speaking ? 0.3f + 0.3f * std::sin(s_t * 5) : 0);
    if (right > 460) label("ALXamz", 72, 36, Title, T.text);
    ProfileRow me;
    me.name = v.profile;
    for (auto& p : v.profiles) if (p.name == v.profile) me = p;
    float x = right - 38;
    if (hit({x - 18, 18, 36, 36}, act(Action::SwitchProfile))) disc(x, 36, 20, T.accent);
    avatar(me, x, 36, 17);
    x -= 44;
    iconButton(x, 36, 18, I_GEAR, 22, menuOf(s_page) == SettingsPage ? T.accent : T.text, openMenu(SettingsPage, false));
    x -= 32;
    const float stop = 180;
    const std::string who = fit(v.devices.empty() ? v.status : v.devices[v.sel].name, 180, Small);
    float w = wid(who, Small) + 34;
    if (x - w > stop) {
        const bool on = hit({x - w, 21, w, 30}, openMenu(Devices, false));
        round(x - w, 21, w, 30, 15, on ? T.card2 : T.glass ? T.card : alpha(T.side, 200));
        disc(x - w + 15, 36, 4, v.recording ? RED : v.linked ? rgb(0x45, 0xD0, 0x8A) : T.sub);
        label(who, x - w + 24, 36, Small, T.text);
        x -= w + 10;
    }
    if (v.forecast) {
        const std::string t = std::to_string(v.forecast->now) + "°";
        w = wid(t, Small) + 44;
        if (x - w > stop) {
            const bool on = hit({x - w, 21, w, 30}, openMenu(Weather, false));
            round(x - w, 21, w, 30, 15, on ? T.card2 : T.glass ? T.card : alpha(T.side, 200));
            icon(v.forecast->icon, x - w + 18, 36, 18, T.accent);
            label(t, x - w + 32, 36, Small, T.text);
            x -= w + 8;
        }
    }
    for (size_t i = 0; i < v.alerts.size() && i < 3; i++) {  // minuteurs en cours, toujours visibles
        const AlertRow& a = v.alerts[i];
        const std::string t = clockText(a.leftMs);
        w = wid(t, Small) + 42;
        if (x - w < stop) break;
        hit({x - w, 21, w, 30}, [](Action&) { open(Timers); });
        round(x - w, 21, w, 30, 15, a.leftMs <= 0 ? RED : T.glass ? T.card : alpha(T.side, 220));
        arc(x - w + 17, 36, 8, 2.5f, 1, T.card2);
        arc(x - w + 17, 36, 8, 2.5f, a.totalMs > 0 ? std::min(1.0f, std::max(0.0f, (float)a.leftMs / a.totalMs)) : 0, T.accent);
        label(t, x - w + 31, 36, Small, T.text);
        x -= w + 8;
    }
}

// ---------------------------------------------------------------- Lecteur
static void playerBar(const View& v, const Rect& r)
{
    glass(r, 22);
    const float cy = r.y + r.h / 2, sideW = std::min(330.0f, r.w * 0.29f);
    const Rect art = {r.x + 10, r.y + 10, r.h - 20, r.h - 20};
    if (v.pic[6]) imageIn(v.pic[6], art.x, art.y, art.w, art.h, 13, true);
    else cover(0, art, 13, v.song, I_NOTE);
    label0(fit0(v.song, sideW - 84, Body), art.x + art.w + 14, cy - 10, Body, T.text);
    label(fit(v.music == 1 ? "Chargement…" : v.artist, sideW - 84, Small), art.x + art.w + 14, cy + 11, Small, T.sub);
    // Commandes et position
    const float mx = r.x + r.w / 2, half = std::min(290.0f, r.w / 2 - sideW - 16), top = r.y + 26;
    auto skip = [&](float x, int ico, bool can, Fn fn) {
        if (can) iconButton(x, top, 17, ico, 24, T.text, std::move(fn));
        else icon(ico, x, top, 24, T.card2);
    };
    skip(mx - 100, I_PREV, v.canSkip, act(Action::Previous));
    skip(mx - 54, I_BACK10, v.canSeek, act(Action::Seek, (int)std::max(0LL, v.posMs - 10000)));
    iconButton(mx, top, 19, v.music == 3 ? I_PLAY : I_PAUSE, 24, T.onAccent, act(Action::PlayPause), T.accent);
    skip(mx + 54, I_FWD10, v.canSeek, act(Action::Seek, (int)v.posMs + 10000));
    skip(mx + 100, I_NEXT, v.canSkip, act(Action::Next));
    const Rect bar = {mx - half + 48, r.y + 49, 2 * half - 96, 18};
    if (v.lenMs > 0) {
        const long long len = v.lenMs;
        const float p = slider(1, bar, std::min(1.0f, (float)v.posMs / len), [=](float x, Action& a) { a.kind = Action::Seek; a.arg = (int)(x * len); }, v.canSeek);
        label(clockText(s_slide == 1 ? (long long)(p * len) : v.posMs, true), bar.x - 10, bar.y + 9, Small, T.sub, Right);
        label(clockText(len, true), bar.x + bar.w + 10, bar.y + 9, Small, T.sub);
    } else {
        round(bar.x, bar.y + 7, bar.w, 4, 2, T.card2);
        const float p = v.music == 2 ? 0.5f + 0.5f * std::sin(s_t * 1.4f) : 0.5f;
        round(bar.x + (bar.w - 60) * p, bar.y + 7, 60, 4, 2, T.accent);
        label(v.music == 3 ? "En pause" : "En direct", bar.x + bar.w + 10, bar.y + 9, Small, T.sub);
        label(clockText(v.posMs, true), bar.x - 10, bar.y + 9, Small, T.sub, Right);
    }
    // À droite : paroles, volume, arrêt
    float x = r.x + r.w - 32;
    iconButton(x, cy, 17, I_STOP, 24, T.sub, act(Action::StopSound, 1));
    const float vw = std::min(120.0f, sideW - 160);
    x -= 34;
    if (vw > 40) {
        slider(2, {x - vw, cy - 12, vw, 24}, v.prefs.volume / 100.0f, [](float p, Action& a) { a.kind = Action::Volume; a.arg = (int)(p * 100 + 0.5f); });
        icon(I_VOLUME, x - vw - 20, cy, 20, T.sub);
        x -= vw + 40;
    }
    const std::string l = "Paroles";
    const float lw = wid(l, Small) + 24;
    const Rect b = {x - lw - 6, cy - 15, lw, 30};
    const bool on = hit(b, act(Action::Lyrics));
    round(b.x, b.y, b.w, b.h, 15, v.lyricsOn ? T.accent : on ? mix(T.card2, T.text, 0.1f) : T.card2);
    label(l, b.x + lw / 2, cy, Small, v.lyricsOn ? T.onAccent : T.text, Center);
}

// ---------------------------------------------------------------- Panneau de droite : fiche, paroles, ou coup d'œil sur la journée
static int weatherIcon(const std::string& s)
{
    for (const char* k : {"oleil", "nsoleill", "clair", "Clair", "égagé"})
        if (s.find(k) != std::string::npos) return I_SUN;
    return I_CLOUD;
}
static void timerRow(const AlertRow& a, int i, const Rect& r)
{
    const bool late = a.leftMs <= 0;
    panel(r, 14, late ? RED : T.card, !late);
    const float cy = r.y + r.h / 2, R = r.h / 2 - 11, cx = r.x + r.h / 2 + 2;
    disc(cx, cy, R, late ? mix(RED, WHITE, 0.25f) : T.card2);
    arc(cx, cy, R, 3, a.totalMs > 0 ? std::min(1.0f, std::max(0.0f, (float)a.leftMs / a.totalMs)) : 0, late ? WHITE : T.accent);
    icon(a.label == "Minuteur" ? I_TIMER : I_ALARM, cx, cy, 20, late ? WHITE : T.text);
    label(clockText(a.leftMs), r.x + r.h + 8, cy - 9, Title, late ? WHITE : T.text);
    label(fit(a.label, r.w - r.h - 54, Small), r.x + r.h + 8, cy + 13, Small, late ? WHITE : T.sub);
    iconButton(r.x + r.w - 28, cy, 15, I_CLOSE, 20, late ? WHITE : T.sub, act(Action::TimerCancel, i));
}
static void cardPanel(const View& v, const Rect& r)
{
    const Card& c = *v.card;
    const float x = r.x + 22, w = r.w - 44;
    float y = scrollBegin(PANEL, r) + 18;
    if (c.kind == Card::Weather) {
        y += para0(c.title, x, y, w, Title, T.text, 27, 2);
        label(fit(c.sub, w, Small), x, y + 10, Small, T.sub);
        y += 32;
        if (v.pic[0]) imageIn(v.pic[0], x, y, 84, 70, 0, false);
        else icon(c.icon ? c.icon : weatherIcon(c.body), x + 40, y + 36, 64, T.accent);
        label(c.now, x + 98, y + 32, Clock, T.text);
        y += 84;
        y += para0(c.body, x, y, w, Body, T.text, 21, 6) + 6;
        if (!c.high.empty()) {
            label("Max " + c.high + "   Min " + c.low, x, y + 9, Body, T.sub);
            y += 30;
        }
        for (size_t i = 0; i < c.days.size(); i++) {
            rect(x, y, w, 1, T.line);
            label(fit(c.days[i].name, w - 150, Body), x, y + 25, Body, T.text);
            if (i < 5 && v.pic[1 + i]) imageIn(v.pic[1 + i], x + w - 142, y + 8, 40, 34, 0, false);
            else icon(c.days[i].icon ? c.days[i].icon : I_CLOUD, x + w - 122, y + 25, 24, T.accent);
            label(c.days[i].high, x + w - 44, y + 25, Body, T.text, Right);
            label(c.days[i].low, x + w, y + 25, Body, T.sub, Right);
            y += 50;
        }
    } else {
        if (v.pic[0]) {
            const float h = std::min(300.0f, w * imageH(v.pic[0]) / std::max(1, imageW(v.pic[0])));
            imageIn(v.pic[0], x, y, w, h, 12, true);
            y += h + 16;
        }
        y += para0(c.title, x, y, w, Title, T.text, 27) + 7;
        if (!c.sub.empty()) {
            label(fit(c.sub, w, Small), x, y + 9, Small, T.accent);
            y += 28;
        }
        for (auto& k : c.rows) {
            const bool two = !k.second.empty();
            const float dx = two ? std::min(w * 0.35f, wid(k.first, Body) + 16) : 0;
            const float h = std::max(1, (int)wrap(two ? k.second : k.first, w - dx, Body).size()) * 21;
            rect(x, y, w, 1, T.line);
            if (two) label(fit(k.first, dx - 6, Body), x, y + 20, Body, T.accent);
            para(two ? k.second : k.first, x + dx, y + 9, w - dx, Body, T.text, 21);
            y += h + 18;
        }
        y += para0(c.body, x, y, w, Body, mix(T.text, T.sub, 0.25f), 22) + 10;
    }
    scrollEnd(PANEL, r, y + 14);
}
static void lyricsPanel(const View& v, const Rect& r)
{
    const float x = r.x + 24, w = r.w - 48;
    const Rect in = r;
    if (!v.lyrics || v.lyrics->empty()) return nothing(in, I_NOTE, "", v.lyricsBusy ? "Recherche des paroles…" : "Pas de paroles pour ce morceau.");
    const auto& l = *v.lyrics;
    const bool synced = l[0].ms >= 0 && v.lenMs > 0;
    int now = -1;
    while (synced && now + 1 < (int)l.size() && l[now + 1].ms <= v.posMs + 250) now++;
    static int followed = -1;
    Scroll& s = s_scrolls[PANEL];
    float y = scrollBegin(PANEL, in);
    const float y0 = y;
    y += 8;
    for (int i = 0; i < (int)l.size(); i++) {
        const std::string& t = l[i].text.empty() ? (synced ? "♪" : " ") : l[i].text;
        const float h = para(t, x, y, w, i == now ? Title : Body, 0, i == now ? 27 : 23, 1000, false);
        if (synced && i == now && now != followed) {  // la ligne chantée reste au milieu
            s.to = std::max(0.0f, y - y0 - in.h * 0.38f);
            followed = now;
        }
        if (seen(y, h)) {
            const Rect line = {x - 8, y - 3, w + 16, h + 6};
            const bool on = synced && v.canSeek && hit(line, act(Action::Seek, (int)l[i].ms));
            para(t, x, y, w, i == now ? Title : Body, i == now ? T.accent : on ? T.text : !synced ? T.text : i < now ? alpha(T.sub, 140) : T.sub, i == now ? 27 : 23);
        }
        y += h + 10;
    }
    scrollEnd(PANEL, in, y + (synced ? in.h * 0.4f : 16));
}
static void dayPanel(const View& v, const Rect& r)
{
    const float x = r.x + 20, w = r.w - 40;
    float y = scrollBegin(PANEL, r);
    if (v.pic[8]) {
        const Rect p = {x, y, w, std::floor(w * 0.62f)};
        imageIn(v.pic[8], p.x, p.y, p.w, p.h, 16, true);
        for (int i = 0; i < 80; i++) {
            push({p.x, p.y + p.h - 80 + i, p.w, 1});
            round(p.x, p.y, p.w, p.h, 16, rgb(0, 0, 0, i * 2));
            pop();
        }
        label(v.clock, p.x + 16, p.y + p.h - 44, Big, WHITE);
        label(v.date, p.x + 16, p.y + p.h - 18, Small, WHITE);
        y += p.h + 14;
    } else {
        panel({x, y, w, 122}, 16, T.card);
        label(v.clock, x + 20, y + 48, Clock, T.text);
        label(v.date, x + 22, y + 96, Body, T.sub);
        y += 136;
    }
    const Rect wake = {x, y, w, 58};
    const bool on = cardButton(wake, act(Action::ToggleWake));
    icon(I_WAVES, x + 28, y + 29, 24, v.prefs.wake ? T.accent : T.sub);
    label("Dis « Alexa »", x + 54, y + 20, Body, T.text);
    label(v.prefs.wake ? "Le PC écoute" : "Mot magique désactivé", x + 54, y + 39, Small, T.sub);
    toggle(x + w - 58, y + 29, v.prefs.wake, on, "wake");
    y += 70;
    for (size_t i = 0; i < v.alerts.size(); i++, y += 80) timerRow(v.alerts[i], i, {x, y, w, 70});
    if (!v.nextEvent.empty()) {
        const float h = 40 + para0(v.nextEvent, 0, 0, w - 70, Body, 0, 20, 3, false);
        cardButton({x, y, w, h}, go(Calendar));
        icon(I_CAL, x + 28, y + h / 2, 24, T.accent);
        label("Prochain rendez-vous", x + 54, y + 18, Small, T.sub);
        para0(v.nextEvent, x + 54, y + 28, w - 70, Body, T.text, 20, 3);
        y += h + 12;
    }
    for (size_t i = 0; i < v.notes.size() && i < 3; i++) {
        const float h = 24 + para0(v.notes[i], 0, 0, w - 32, Body, 0, 20, 3, false);
        const bool hot = hit({x, y, w, h}, go(Notes));
        round(x, y, w, h, 12, hot ? mix(PAPER, WHITE, 0.3f) : PAPER);
        para0(v.notes[i], x + 16, y + 11, w - 32, Body, INK, 20, 3);
        y += h + 10;
    }
    scrollEnd(PANEL, r, y + 10);
}

// ---------------------------------------------------------------- Accueil : la conversation
static int quickIcon(const std::string& s)
{
    static const std::pair<const char*, int> K[] = {{"heure", 0xe8b5}, {"temps", I_SUN}, {"météo", I_SUN}, {"blague", 0xe7f2}, {"umière", I_BULB}, {"minuteur", I_TIMER}, {"infos", I_NEWS}, {"actu", I_NEWS}, {"top", I_STOP}, {"musique", I_NOTE}, {"recette", I_CHEF}, {"liste", I_LIST}, {"alarme", I_ALARM}, {"éveil", I_ALARM}, {"adio", I_RADIO}};
    for (auto& k : K)
        if (s.find(k.first) != std::string::npos) return k.second;
    return I_CHAT;
}
static void homePage(const View& v, const Rect& r)
{
    bool talked = false;
    for (auto& m : s_log) talked = talked || m.who != Bubble::Info;
    const float w = std::min(talked ? 760.0f : 640.0f, r.w - 40), x = std::floor(r.x + (r.w - w) / 2);
    if (!talked) {  // question au centre, champ, puis raccourcis
        const int h = atoi(v.clock.c_str());
        const std::string hello = L(h >= 5 && h < 18 ? "Bonjour" : "Bonsoir") + (v.profile.empty() ? "" : " " + v.profile), ask = L(!v.linked && !v.busy ? "relie ton compte pour commencer" : "que puis-je faire pour toi ?");
        const float cx = r.x + r.w / 2;
        float y = std::max(r.y + 20, std::floor(r.y + r.h * 0.40f) - 80);
        const Color title = v.prefs.voice == 2 ? T.text : alpha(T.text, (int)(255 * std::max(0.0f, 1 - s_fx * 1.6f)));  // la question s'efface devant l'animation
        const float at = y;
        if (wid(hello + ", " + ask, Big) < r.w - 40) label0(hello + ", " + ask, cx, y + 20, Big, title, Center), y += 64;
        else {
            label0(fit0(hello + ",", r.w - 30, Big), cx, y, Big, title, Center);
            for (auto& l : wrap(ask, r.w - 30, Big)) label0(l, cx, y += 40, Big, title, Center);
            y += 44;
        }
        s_orbY = v.prefs.voice == 1 ? std::max(r.y + 60, at - 30) : (at + y) / 2 - 12;
        composer(v, {x, y, w, 60}, true);
        y += 82;
        if (!v.linked && !v.busy) {
            const float a = pillW("Relier mon compte", 1), b = pillW("Importer depuis ma 3DS", 1);
            const bool two = a + b + 10 < w;
            pill({two ? cx - (a + b + 10) / 2 : cx - a / 2, y, a, 40}, "Relier mon compte", I_LINK, act(Action::Link), true);
            if (!two) y += 48;
            pill({two ? cx - (a + b + 10) / 2 + a + 10 : cx - b / 2, y, b, 40}, "Importer depuis ma 3DS", I_SYNC, act(Action::PcSync));
            y += 56;
        } else {
            for (size_t i = 0; i < v.quick.size();) {  // rangées centrées
                size_t e = i;
                float lw = 0;
                while (e < v.quick.size()) {
                    const float k = std::min(w, pillW(v.quick[e], 1));
                    if (e > i && lw + k + 8 > w) break;
                    lw += k + (e > i ? 8 : 0);
                    e++;
                }
                float px = std::floor(cx - lw / 2);
                if (y + 38 > r.y + r.h - 30) break;
                for (; i < e; i++) {
                    const Rect c = {px, y, std::min(w, pillW(v.quick[i], 1)), 36};
                    pill(c, v.quick[i], quickIcon(v.quick[i]), act(Action::Quick, i));
                    if (!v.dialog) rightHit(c, act(Action::EditQuick, i));
                    px += c.w + 8;
                }
                y += 45;
            }
            y += 8;
        }
        for (size_t i = s_log.size() > 2 ? s_log.size() - 2 : 0; i < s_log.size(); i++) {
            const Lines& l = wrap(s_log[i].text, w, Small);
            for (size_t k = 0; k < l.size() && k < 4 && y + 20 < r.y + r.h; k++, y += 18) text(l[k], cx, y, Small, T.sub, Center);
            y += 6;
        }
        return;
    }
    const Rect box = {x, r.y + r.h - 78, w, 58};
    float bottom = box.y - 12;
    if (!v.quick.empty()) {  // raccourcis, sur une ligne
        const float cy = box.y - 28;
        float cx = x;
        for (size_t i = 0; i < v.quick.size(); i++) {
            const Rect c = {cx, cy - 17, std::min(260.0f, pillW(v.quick[i], 0)), 34};
            if (c.x + c.w > x + w) break;
            pill(c, v.quick[i], 0, act(Action::Quick, i));
            if (!v.dialog) rightHit(c, act(Action::EditQuick, i));
            cx += c.w + 8;
        }
        bottom = cy - 24;
        s_orbY = cy - (v.prefs.voice == 1 ? 104 : 80);
        if (v.prefs.voice != 2) bottom -= std::floor((v.prefs.voice == 1 ? 172 : 128) * s_fx);  // la conversation laisse la place à l'animation
    }
    const Rect in = {r.x, r.y, r.w, bottom - r.y};
    float total = 0;  // une conversation courte se pose juste au-dessus du champ
    float y = scrollBegin(CHAT, in) + 12;
    const float y0 = y;
    static float gap = 0;
    y += gap;
    for (auto& m : s_log) {
        const float in01 = std::min(1.0f, (s_now - m.at) / 180.0f), up = std::floor((1 - in01) * (1 - in01) * 16);
        if (in01 < 1) s_anim = true;
        if (m.who == Bubble::Info) {
            float ly = y + 4;
            for (auto& l : wrap(m.text, w - 80, Small)) {  // message de l'application : traduit
                if (seen(ly, 18)) text(l, x + w / 2, ly, Small, T.sub, Center);
                ly += 18;
            }
            y = ly + 14;
            continue;
        }
        const bool me = m.who == Bubble::Me;
        Raw raw;
        const Lines& l = wrap(m.text, me ? w * 0.72f - 36 : w - 50, Body);
        float lw = 0;
        for (auto& s : l) lw = std::max(lw, wid(s, Body));
        const float h = l.size() * 23 + (me ? 20 : 8), bw = lw + 36, bx = me ? x + w - bw : x + 44;
        if (seen(y, h + 20)) {
            if (me) round(bx, y + up, bw, h, 20, T.glass ? T.soft : T.solid);
            else ring(x + 15, y + 15 + up, 12, 0);
            const std::string said = m.text;
            rightHit({bx - 10, y, bw + 20, h}, [=](Action&) {
                window::copy(said);
                s_toast = "Message copié.";
                s_toastUntil = platform::nowMs() + 1800;
                s_toastBad = s_toastAlways = true;
            });
            for (size_t i = 0; i < l.size(); i++) text(l[i], me ? bx + 18 : bx, y + (me ? 10 : 4) + i * 23 + up, Body, T.text);
        }
        y += h + 18;
        if (!m.image.empty()) {
            const float iw = std::min(300.0f, w - 60), ih = std::floor(iw * 0.62f);
            if (seen(y, ih)) {
                const Rect c = {x + 44, y - 4, iw, ih};
                const int id = thumb(m.image);
                if (id) imageIn(id, c.x, c.y, c.w, c.h, 18, true);
                else round(c.x, c.y, c.w, c.h, 18, T.card);
                const float tw = std::min(iw - 20, wid(m.title, Small) + 22);
                round(c.x + 10, c.y + ih - 36, tw, 26, 13, rgb(0, 0, 0, 150));
                label0(fit0(m.title, tw - 20, Small), c.x + 21, c.y + ih - 23, Small, WHITE);
            }
            y += ih + 14;
        }
    }
    if (v.busy && v.linked) {
        ring(x + 15, y + 15, 12, 0.3f + 0.3f * std::sin(s_t * 5));
        dots(x + 50, y + 16, T.text);
        label(v.status, x + 96, y + 15, Small, T.sub);
        y += 44;
    }
    total = y - y0 - gap;
    gap = std::max(0.0f, in.h - 30 - total);
    scrollEnd(CHAT, in, y + 6);
    composer(v, box, true);
}

// ---------------------------------------------------------------- Musique
static bool s_searched = false;
static void searchPage(const View& v, const Rect& r)  // annuaire des radios
{
    const float x = r.x + PAD, w = r.w - 2 * PAD;
    const std::string b = "Nom, style, pays…";
    pill({x, r.y, pillW(b, 1), 36}, b, I_IDEA, act(Action::RadioSearch));
    if (v.searching) dots(x + pillW(b, 1) + 18, r.y + 20, T.accent);
    const Rect in = {r.x, r.y + 50, r.w, r.h - 50};
    if (v.found.empty()) return nothing(in, I_RADIO, "", v.searching ? "Recherche…" : "Des milliers de radios du monde entier. Cherche un nom, par exemple « jazz » ou « RTL ».");
    float y = scrollBegin(Music, in);
    for (size_t i = 0; i < v.found.size(); i++, y += 68) {
        if (!seen(y, 68)) continue;
        const RadioHit& h = v.found[i];
        const bool on = hit({x, y, w, 60}, act(Action::RadioTry, i));
        round(x, y, w, 60, 16, on ? T.card2 : T.card);
        const int id = thumb(h.image);
        if (id) imageIn(id, x + 8, y + 8, 44, 44, 10, true);
        else {
            tint({x + 8, y + 8, 44, 44}, 10, h.name, i);
            icon(I_RADIO, x + 30, y + 30, 22, WHITE);
        }
        if (on) disc(x + 30, y + 30, 15, T.accent), icon(I_PLAY, x + 30, y + 30, 20, T.onAccent);
        label0(fit0(h.name, w - 130, Body), x + 66, y + 21, Body, T.text);
        label0(fit0(h.sub, w - 130, Small), x + 66, y + 42, Small, T.sub);
        bool have = false;
        for (auto& n : v.radios) have = have || n == h.name;
        iconButton(x + w - 30, y + 30, 17, have ? I_CHECK : I_ADD, 22, have ? T.accent : T.text, act(Action::RadioAdd, i));
    }
    label("Annuaire libre radio-browser.info", x, y + 12, Small, T.sub);
    scrollEnd(Music, in, y + 34);
}
static void musicPage(const View& v, Rect r)
{
    const std::vector<std::string>& l = s_music == 1 ? v.files : v.radios;
    if (v.music && r.h > 420) {  // morceau en cours, en grand
        const Rect c = {r.x + PAD, r.y, r.w - 2 * PAD, 168};
        round(c.x, c.y, c.w, c.h, 18, T.soft);
        cover(v.pic[6], {c.x + 12, c.y + 12, 144, 144}, 14, v.song, I_NOTE);
        const float tx = c.x + 176, tw = c.w - 192;
        label(v.music == 1 ? "Chargement…" : v.music == 3 ? "En pause" : "En lecture", tx, c.y + 34, Small, T.accent);
        const float h = para0(v.song, tx, c.y + 48, tw, Title, T.text, 27, 2);
        para0(v.artist, tx, c.y + 56 + h, tw, Body, T.sub, 21, 2);
        r.y += 184;
        r.h -= 184;
    }
    segments(r.x + PAD, r.y, {"Mes radios", "Mes MP3", "Trouver une radio"}, s_music, [](int i) { return [=](Action& a) { s_music = i; s_scrolls.erase(Music); if (i == 2 && !s_searched) { a.kind = Action::RadioSearch; s_searched = true; } }; });
    const Rect in = {r.x, r.y + 54, r.w, r.h - 54};
    if (s_music == 2) return searchPage(v, in);
    if (l.empty()) return nothing(in, I_NOTE, s_music ? "Aucun MP3" : "", s_music ? "Mets des fichiers MP3 dans ton dossier Musique, puis relance l'application. Tu peux aussi en déposer directement dans la fenêtre." : "Aucune radio.");
    const float x = r.x + PAD, w = r.w - 2 * PAD;
    float y = scrollBegin(Music, in);
    if (s_music) {
        for (size_t i = 0; i < l.size(); i++, y += 50) {
            if (!seen(y, 50)) continue;
            const bool now = (int)i == v.playingFile, on = hit({x, y, w, 46}, act(now ? Action::PlayPause : Action::PlayFile, i));
            if (now || on) round(x, y, w, 46, 10, now ? T.soft : T.card);
            if (on || now) icon(now && v.music != 3 ? I_PAUSE : I_PLAY, x + 26, y + 23, 20, T.accent);
            else label(std::to_string(i + 1), x + 26, y + 23, Small, T.sub, Center);
            label0(fit0(l[i], w - 80, Body), x + 56, y + 23, Body, now ? T.accent : T.text);
        }
        return scrollEnd(Music, in, y + 20);
    }
    float cw;
    const int n = columns(w, 170, 16, cw);
    const float ch = std::floor(cw * 0.72f);
    for (size_t i = 0; i < l.size(); i++) {
        const Rect c = {x + (i % n) * (cw + 16), y + (int)(i / n) * (ch + 50), cw, ch};
        if (!seen(c.y, ch + 50)) continue;
        const bool now = (int)i == v.playing && v.music, on = hit({c.x, c.y, cw, ch + 34}, act(now ? Action::PlayPause : Action::PlayRadio, i));
        tint(c, 14, l[i], i);
        if (on) iconButton(c.x + cw - 26, c.y + 26, 15, I_TRASH, 20, WHITE, act(Action::RadioDrop, i), rgb(0, 0, 0, 110));
        else icon(I_RADIO, c.x + cw - 26, c.y + 26, 24, rgb(255, 255, 255, 120));
        para0(l[i], c.x + 16, c.y + ch - 12 - 27 * std::min<size_t>(2, wrap(l[i], cw - 32, Title).size()), cw - 32, Title, WHITE, 27, 2);
        if (now || on) {
            disc(c.x + 30, c.y + 30, 18, now ? T.accent : rgb(255, 255, 255, 235));
            icon(now && v.music != 3 ? I_PAUSE : I_PLAY, c.x + 30, c.y + 30, 24, now ? T.onAccent : rgb(0x10, 0x18, 0x24));
        }
        label(fit(now ? v.music == 1 ? "Connexion…" : v.music == 3 ? "En pause" : "En direct" : "Radio", cw, Small), c.x + 2, c.y + ch + 15, Small, now ? T.accent : T.sub);
    }
    scrollEnd(Music, in, y + (int)((l.size() + n - 1) / n) * (ch + 50) + 10);
}

// ---------------------------------------------------------------- Maison
static void housePage(const View& v, const Rect& r)
{
    const float x = r.x + PAD, w = r.w - 2 * PAD, h = 112;
    float y = scrollBegin(House, r), cw;
    const int n = columns(w, 165, 10, cw);
    static const Color WARM = rgb(0x6B, 0x4A, 0x38), WARM_TEXT = rgb(0xFF, 0xC3, 0x9A);
    for (size_t i = 0; i < v.list.rows.size(); i++) {
        const ListRow& k = v.list.rows[i];
        const Rect c = {x + (i % n) * (cw + 10), y + (int)(i / n) * (h + 10), cw, h};
        if (!seen(c.y, h)) continue;
        const bool sw = k.look == ListRow::Toggle, lit = sw && k.on && !k.faded, heat = k.icon == 0xf076, scene = k.icon == I_ROUTINE;
        const size_t deg = k.sub.find("°");
        const bool useful = sw || k.more || scene || k.look == ListRow::Arrow;
        const bool on = useful && hit(c, act(!sw && k.more ? Action::RowOpen : Action::Row, i));
        Color back = heat ? (T.light ? rgb(0xFF, 0xE4, 0xD2) : WARM) : lit ? T.soft : T.card, ink = heat ? (T.light ? rgb(0x8A, 0x45, 0x1C) : WARM_TEXT) : k.faded ? T.sub : T.text;
        if (T.glass && heat) back = alpha(back, 170);
        round(c.x, c.y, c.w, c.h, 16, on ? mix(back, T.light ? T.accent : WHITE, 0.08f) : back);
        label0(fit0(k.title, cw - 26, Body), c.x + 13, c.y + 21, Body, ink);
        std::string state = k.sub;
        if (scene) state = "Scène";
        if (k.value >= 0 && lit) state = L("Allumé") + " · " + std::to_string(k.value) + " %";
        if (heat && deg != std::string::npos) {  // température en grand
            size_t b = deg;
            while (b > 0 && (isdigit((unsigned char)k.sub[b - 1]) || strchr(".,- ", k.sub[b - 1]))) b--;
            while (k.sub[b] == ' ') b++;
            label(trim(k.sub.substr(b, deg - b)) + "°", c.x + 13, c.y + h - 28, Big, ink);
            state = "Température";
        } else icon(k.icon, c.x + 26, c.y + h - 26, 26, lit ? T.accent : k.faded ? T.sub : T.text);
        label(fit(state, cw - 26, Small), c.x + 13, c.y + 41, Small, heat ? ink : T.sub);
        const bool details = k.more || k.value >= 0;
        if (details) iconButton(c.x + cw - 20, c.y + h - 26, 15, 0xe5d4, 22, T.text, act(Action::RowOpen, i));
        if (k.value >= 0 && lit)
            slider(1000 + i, {c.x + 48, c.y + h - 38, cw - 48 - 44, 24}, k.value / 100.0f, [=](float q, Action& a) { a.kind = Action::RowStep; a.arg = i * 2; a.text = std::to_string(std::max(5, (int)(q * 100 + 0.5f))); });
        else if (scene) icon(I_PLAY, c.x + cw - 22, c.y + h - 26, 22, T.accent);
    }
    scrollEnd(House, r, y + (int)((v.list.rows.size() + n - 1) / n) * (h + 10) + 14);
}
static Rect modal(float w, float h)  // tout ce qui est dessous n'est plus cliquable
{
    s_blocked = false;
    s_hits.clear();
    s_areas.clear();
    s_clips.clear();
    unclip();
    s_cursor = window::Arrow;
    rect(0, 0, W, H, rgb(0, 0, 0, 150));
    w = std::min(w, W - 40);
    h = std::min(h, H - 40);
    const Rect r = {std::floor((W - w) / 2), std::floor((H - h) / 2 + 26 * s_move), w, h};
    shadow(r, 20);
    sheet(r, 20);
    return r;
}
static void homeModal(const View& v)
{
    const HomeView& h = v.home;
    const Rect r = modal(460, 112 + (h.power ? 62 : 0) + (h.thermo ? 120 : 0) + (h.dim ? 76 : 0) + (h.color ? 92 : 0) + (h.white ? 86 : 0));
    hit({0, 0, W, H}, go(House));
    hit(r, [](Action&) {});
    s_cursor = window::Arrow;
    const float x = r.x + PAD, w = r.w - 2 * PAD;
    disc(x + 22, r.y + 48, 22, h.on ? T.accent : T.card2);
    icon(h.thermo ? 0xf076 : I_BULB, x + 22, r.y + 48, 24, h.on ? T.onAccent : T.text);
    label0(fit0(h.name, w - 110, Title), x + 58, r.y + 38, Title, T.text);
    label(fit(h.info.empty() ? h.power ? h.on ? "Allumé" : "Éteint" : "" : h.info, w - 110, Small), x + 58, r.y + 62, Small, T.sub);
    iconButton(r.x + r.w - 38, r.y + 42, 17, I_CLOSE, 20, T.text, go(House), T.card2);
    float y = r.y + 96;
    if (h.power) {
        const bool on = hit({x, y, w, 46}, act(Action::HomePower));
        round(x, y, w, 46, 12, T.card2);
        label(h.on ? "Allumé" : "Éteint", x + 18, y + 23, Body, T.text);
        toggle(x + w - 60, y + 23, h.on, on, "home" + h.name);
        y += 62;
    }
    if (h.thermo) {
        char b[16];
        snprintf(b, sizeof(b), "%.1f°", h.target);
        label(h.target > 0 ? b : "--", r.x + r.w / 2, y + 50, Clock, T.text, Center);
        iconButton(x + 40, y + 50, 24, I_MINUS, 24, T.text, act(Action::HomeTemp, -1), T.card2);
        iconButton(x + w - 40, y + 50, 24, I_ADD, 24, T.text, act(Action::HomeTemp, 1), T.card2);
        y += 120;
    }
    if (h.dim) {
        const int b = h.bright < 0 ? 100 : h.bright;
        label("Intensité", x, y + 8, Small, T.sub);
        const float p = slider(3, {x + 8, y + 24, w - 72, 28}, b / 100.0f, [](float q, Action& a) { a.kind = Action::HomeDim; a.text = std::to_string(std::max(5, (int)(q * 100 + 0.5f))); });
        label(std::to_string((int)(p * 100 + 0.5f)) + " %", x + w, y + 38, Body, T.text, Right);
        y += 76;
    }
    auto swatches = [&](const char* name, const Swatch* s, int n, Action::Kind k) {
        label(name, x, y + 8, Small, T.sub);
        const float gap = std::min(50.0f, w / n);
        for (int i = 0; i < n; i++) {
            const float cx = x + 19 + i * gap, cy = y + 46;
            const bool on = hit({cx - 19, cy - 19, 38, 38}, act(k, i));
            if (on) disc(cx, cy, 20, T.text);
            disc(cx, cy, 17, hex(s[i].rgb));
        }
    };
    if (h.color) {
        swatches("Couleur", COLORS, 8, Action::HomeColor);
        y += 92;
    }
    if (h.white) swatches("Blanc", WHITES, 5, Action::HomeWhite);
    (void)v;
}

// ---------------------------------------------------------------- Minuteurs
static int s_timer = 300, s_alarm = 7 * 60;  // secondes ; minutes depuis minuit
static void stepper(float cx, float y, const std::string& v, const char* unit, std::function<void(int)> turn)
{
    iconButton(cx, y + 14, 15, I_UP, 24, T.sub, [=](Action&) { turn(1); });
    label(v, cx, y + 62, Clock, T.text, Center);
    iconButton(cx, y + 112, 15, I_DOWN, 24, T.sub, [=](Action&) { turn(-1); });
    label(unit, cx, y + 138, Small, T.sub, Center);
    if (!s_blocked) s_areas.push_back({cross({cx - 40, y, 80, 130}, zone()), nullptr, turn});
}
static std::string two(int n) { char b[8]; snprintf(b, sizeof(b), "%02d", n); return b; }
static void timersPage(const View& v, const Rect& r)
{
    const float x = r.x + PAD, w = r.w - 2 * PAD;
    float y = scrollBegin(Timers, r), cw;
    if (!v.alerts.empty()) {  // en cours
        label("En cours", x, y + 12, Title, T.text);
        y += 40;
        {
            const int m = columns(w, 260, 14, cw);
            for (size_t i = 0; i < v.alerts.size(); i++) timerRow(v.alerts[i], i, {x + (i % m) * (cw + 14), y + (int)(i / m) * 90.0f, cw, 76});
            y += (int)((v.alerts.size() + m - 1) / m) * 90;
        }
    }
    const int n = std::min(3, columns(w, 300, 16, cw));
    cw = std::floor((w - (n - 1) * 16) / n);
    const float h = 316;
    auto at = [&](int i, const char* name, int ico) {
        const Rect c = {x + (i % n) * (cw + 16), y + (i / n) * (h + 16), cw, h};
        panel(c, 18, T.card);
        icon(ico, c.x + 30, c.y + 30, 24, T.accent);
        label(name, c.x + 52, c.y + 30, Title, T.text);
        return c;
    };
    Rect c = at(0, "Minuteur", I_TIMER);
    float cx = c.x + cw / 2;
    auto turn = [](int step) { return [=](int d) { s_timer = std::min(86399, std::max(0, s_timer + d * step)); }; };
    stepper(cx - 92, c.y + 54, two(s_timer / 3600), "h", turn(3600));
    stepper(cx, c.y + 54, two(s_timer / 60 % 60), "min", turn(60));
    stepper(cx + 92, c.y + 54, two(s_timer % 60), "s", turn(5));
    label(":", cx - 46, c.y + 112, Big, T.sub, Center);
    label(":", cx + 46, c.y + 112, Big, T.sub, Center);
    static const int PRE[] = {60, 180, 300, 600, 900, 1800};
    const float pw = (cw - 40 - 5 * 6) / 6;
    for (int i = 0; i < 6; i++) {
        const Rect p = {c.x + 20 + i * (pw + 6), c.y + 212, pw, 30};
        const bool on = hit(p, [=](Action&) { s_timer = PRE[i]; });
        round(p.x, p.y, p.w, p.h, 9, s_timer == PRE[i] ? T.soft : on ? mix(T.card2, T.text, 0.1f) : T.card2);
        label(std::to_string(PRE[i] / 60) + "'", p.x + pw / 2, p.y + 15, Small, s_timer == PRE[i] ? T.accent : T.text, Center);
    }
    button({c.x + 20, c.y + h - 60, cw - 40, 42}, "Démarrer", I_PLAY, Primary, [](Action& a) { if (s_timer > 0) { a.kind = Action::TimerStart; a.arg = s_timer; } });

    c = at(1, "Alarme et rappel", I_ALARM);
    cx = c.x + cw / 2;
    stepper(cx - 52, c.y + 54, two(s_alarm / 60), "heure", [](int d) { s_alarm = (s_alarm + d * 60 + 1440) % 1440; });
    stepper(cx + 52, c.y + 54, two(s_alarm % 60), "minute", [](int d) { s_alarm = s_alarm / 60 * 60 + (s_alarm % 60 / 5 * 5 + d * 5 + 60) % 60; });
    label(":", cx, c.y + 112, Big, T.sub, Center);
    label("Un rappel affiche aussi ton texte.", cx, c.y + 227, Small, T.sub, Center);
    const float bw = (cw - 50) / 2;
    button({c.x + 20, c.y + h - 60, bw, 42}, "Alarme", I_ALARM, Primary, act(Action::AlarmSet, s_alarm));
    button({c.x + 30 + bw, c.y + h - 60, bw, 42}, "Rappel", I_EDIT, Normal, act(Action::ReminderSet, s_alarm));

    c = at(2, "Chronomètre", 0xe8b5);
    cx = c.x + cw / 2;
    const long long ms = v.chronoMs;
    if (v.chronoOn) s_anim = true;
    const float cy = c.y + 148;
    arc(cx, cy, 84, 6, 1, T.card2);
    arc(cx, cy, 84, 6, (ms % 60000) / 60000.0f, T.accent);
    label(clockText(ms, true), cx, cy - 6, ms >= 3600000 ? Title : Big, T.text, Center);
    label("," + two((int)(ms / 10 % 100)), cx, cy + 26, Body, T.sub, Center);
    button({c.x + 20, c.y + h - 60, bw, 42}, v.chronoOn ? "Pause" : ms ? "Reprendre" : "Démarrer", v.chronoOn ? I_PAUSE : I_PLAY, Primary, act(Action::ChronoToggle));
    button({c.x + 30 + bw, c.y + h - 60, bw, 42}, "Zéro", I_REFRESH, Normal, act(Action::ChronoReset));
    y += (3 + n - 1) / n * (h + 16) + 14;

    scrollEnd(Timers, r, y + 10);
}

// ---------------------------------------------------------------- Listes
static void listsPage(const View& v, const Rect& r)
{
    const ListPage& left = s_page == Items ? v.side : v.list;
    const bool wide = r.w > 540;
    float y;
    Rect m = {r.x + PAD, r.y, r.w - 2 * PAD, r.h - 6};
    if (wide) {
        const Rect l = {r.x + PAD, r.y, std::min(230.0f, r.w * 0.34f), r.h - 6};
        y = scrollBegin(LEFT, l);
        for (size_t i = 0; i < left.rows.size(); i++, y += 66) {
            const ListRow& k = left.rows[i];
            const bool sel = s_page == Items && k.title == v.list.title;
            const Rect c = {l.x, y, l.w - 12, 58};
            const bool on = hit(c, act(s_page == Items ? Action::SideRow : Action::Row, i));
            round(c.x, c.y, c.w, c.h, 16, sel ? T.soft : on ? T.card2 : T.card);
            icon(I_LIST, c.x + 26, c.y + 29, 20, sel ? T.accent : T.sub);
            label0(fit0(k.title, c.w - 62, Body), c.x + 48, c.y + 20, Body, T.text);
            label(k.sub, c.x + 48, c.y + 40, Small, T.sub);
        }
        scrollEnd(LEFT, l, y);
        m.x += l.w + 4;
        m.w -= l.w + 4;
    } else {
        float x = m.x;
        y = m.y;
        for (size_t i = 0; i < left.rows.size(); i++) {
            const std::string& t = left.rows[i].title;
            const float w = std::min(m.w, pillW(t, 0));
            if (x + w > m.x + m.w + 1) {
                x = m.x;
                y += 42;
            }
            pill({x, y, w, 34}, t, 0, act(s_page == Items ? Action::SideRow : Action::Row, i), s_page == Items && t == v.list.title);
            x += w + 8;
        }
        m.h -= y + 46 - m.y;
        m.y = y + 46;
    }
    round(m.x, m.y, m.w, m.h, 18, T.glass ? alpha(T.card, 12) : mix(T.side, T.card, 0.45f));
    if (s_page != Items) return nothing(m, I_LIST, "", left.loading ? "Chargement…" : "Choisis une liste.");
    label0(fit0(v.list.title, m.w - 170, Title), m.x + 24, m.y + 34, Title, T.text);
    button({m.x + m.w - 134, m.y + 16, 114, 36}, "Ajouter", I_ADD, Primary, act(Action::ListButton));
    const Rect in = {m.x + 2, m.y + 66, m.w - 4, m.h - 72};
    if (v.list.rows.empty()) return nothing(in, I_LIST, "", v.list.loading ? "Chargement…" : v.list.empty);
    y = scrollBegin(Items, in);
    for (size_t i = 0; i < v.list.rows.size(); i++) {
        const ListRow& k = v.list.rows[i];
        if (k.look == ListRow::Check) {
            if (seen(y, 46)) {
                const bool on = hit({in.x + 10, y, in.w - 24, 44}, act(Action::Row, i));
                if (on) round(in.x + 10, y, in.w - 24, 44, 10, T.card2);
                const float cx = in.x + 36, cy = y + 22;
                if (k.on) disc(cx, cy, 11, T.accent);
                if (k.on) icon(I_CHECK, cx, cy, 16, T.onAccent);
                else arc(cx, cy, 11, 1.8f, 1, T.sub);
                const std::string t = fit0(k.title, in.w - 130, Body);
                label0(t, in.x + 60, cy, Body, k.on ? T.sub : T.text);
                if (k.on) rect(in.x + 60, cy + 1, wid(t, Body), 1.2f, T.sub);
                iconButton(in.x + in.w - 40, cy, 15, I_TRASH, 20, on ? RED : T.card2, act(Action::RowLong, i));
            }
            y += 46;
        } else {
            button({in.x + 22, y + 12, std::min(in.w - 44, buttonW(k.title, k.icon) + 10), 38}, k.title, k.icon, k.title.find("confirmer") != std::string::npos ? Danger : Normal, act(Action::Row, i));
            y += 62;
        }
    }
    scrollEnd(Items, in, y + 8);
}

// ---------------------------------------------------------------- Recettes et actualités
static void picturePage(const View& v, const Rect& r, int fallback)
{
    const float x = r.x + PAD, w = r.w - 2 * PAD;
    float y = scrollBegin(s_page, r), cw;
    size_t first = 0;
    const auto& l = v.list.rows;
    if (s_page == News && w > 620 && !l.empty()) {  // la une
        const Rect c = {x, y, w, 236};
        cardButton(c, act(Action::Row, 0), 18);
        const float iw = std::floor(w * 0.44f);
        cover(thumb(l[0].image), {c.x + 10, c.y + 10, iw, c.h - 20}, 12, l[0].title, fallback);
        const float tx = c.x + iw + 34, tw = w - iw - 58;
        label("À la une", tx, c.y + 30, Small, T.accent);
        const float h = para0(l[0].title, tx, c.y + 46, tw, Title, T.text, 28, 4);
        para0(l[0].sub, tx, c.y + 58 + h, tw, Body, T.sub, 21, std::max(1, (int)((c.h - 74 - h) / 21)));
        y += c.h + 18;
        first = 1;
    }
    const int n = columns(w, 220, 18, cw);
    const float ih = std::floor(cw * 0.6f), ch = ih + (s_page == News ? 92 : 64);
    for (size_t i = first; i < l.size(); i++) {
        const int k = i - first;
        const Rect c = {x + (k % n) * (cw + 18), y + (k / n) * (ch + 18), cw, ch};
        if (!seen(c.y, ch)) continue;
        cardButton(c, act(Action::Row, i), 16);
        const bool web = l[i].title.find("Marmiton") != std::string::npos, fav = l[i].icon == I_STAR;
        cover(web ? 0 : thumb(l[i].image), {c.x + 8, c.y + 8, cw - 16, ih - 8}, 11, l[i].title, web ? I_LINK : l[i].icon ? l[i].icon : fallback, i);
        const int most = s_page == News ? 3 : l[i].sub.empty() ? 2 : 1;
        const float h = para0(l[i].title, c.x + 14, c.y + ih + 12, cw - 28, Body, T.text, 21, most);
        if (s_page != News && !l[i].sub.empty()) label0(fit0(l[i].sub, cw - 28, Small), c.x + 14, c.y + ih + 22 + h, Small, fav ? T.accent : T.sub);
    }
    const int left = l.size() - first;
    scrollEnd(s_page, r, y + (left + n - 1) / n * (ch + 18) + 10);
}
static void recipePage(const View& v, const Rect& r)
{
    const Recipe& d = *v.recipe;
    const bool wide = r.w > 700;
    const float lw = wide ? std::min(340.0f, r.w * 0.38f) : r.w - 2 * PAD, x = r.x + PAD;
    const Rect l = {x, r.y, lw + (wide ? 12 : 28), r.h - (wide ? 12 : 0)};
    float y = scrollBegin(wide ? (int)LEFT : (int)RecipePage, l);
    const float ph = std::floor(std::min(230.0f, lw * 0.62f));
    cover(v.pic[7], {x, y, lw, ph}, 16, d.title, I_CHEF);
    y += ph + 16;
    const float bw = (lw - 10) / 2;
    button({x, y, bw, 40}, "Lire", I_VOLUME, Primary, act(Action::StepRead));
    button({x + bw + 10, y, bw, 40}, "Favorite", v.favorite ? I_STAR : I_STAR_OFF, Normal, act(Action::Favorite));
    y += 50;
    button({x, y, lw, 40}, "Ajouter à ma liste de courses", I_CART, Normal, act(Action::ToCart));
    y += 60;
    label("Ingrédients", x, y + 8, Title, T.text);
    y += 34;
    for (auto& g : d.ingredients) {
        const bool head = g.size() > 2 && g.back() == ':';
        if (!head) disc(x + 5, y + 11, 3, T.accent);
        y += para(g, x + (head ? 0 : 18), y, lw - 20, Body, head ? T.accent : T.text, 21) + 7;
    }
    const float sx = wide ? x + lw + 26 : x, sw = wide ? r.x + r.w - 28 - sx : lw;
    const Rect s = {sx, r.y, sw + 18, r.h};
    if (wide) {
        scrollEnd(LEFT, l, y + 10);
        y = scrollBegin(RecipePage, s);
    } else y += 16;
    label("Préparation", sx, y + 12, Title, T.text);
    label(std::to_string(d.steps.size()) + " étapes", sx + sw, y + 13, Small, T.sub, Right);
    y += 38;
    for (size_t i = 0; i < d.steps.size(); i++) {
        const bool on = v.step == (int)i + 1;
        const int sec = recipe::timerIn(d.steps[i]);
        const float th = para0(d.steps[i], 0, 0, sw - 84, Body, 0, 23, 1000, false), h = std::max(54.0f, th + 32) + (sec ? 44 : 0);
        const Rect c = {sx, y, sw, h};
        if (seen(y, h)) {
            const bool hot = hit(c, act(Action::StepGo, on ? 0 : i + 1));
            panel(c, 14, on ? T.soft : lift(T.card, hot));
            disc(sx + 30, y + 28, 14, on ? T.accent : T.card2);
            label(std::to_string(i + 1), sx + 30, y + 28, Body, on ? T.onAccent : T.text, Center);
            para0(d.steps[i], sx + 60, y + 17, sw - 84, Body, T.text, 23);
            if (sec) {
                const std::string t = L("Minuteur") + " " + (sec >= 3600 && sec % 3600 == 0 ? std::to_string(sec / 3600) + " h" : sec >= 60 ? std::to_string(sec / 60) + " min" : std::to_string(sec) + " s");
                button({sx + 60, y + h - 48, buttonW(t, 1), 34}, t, I_TIMER, Normal, act(Action::StepTimer, i + 1));
            }
        }
        y += h + 10;
    }
    label("Source : Wikilivres, CC BY-SA", sx, y + 10, Small, T.sub);
    scrollEnd(RecipePage, wide ? s : l, y + 32);
}

// ---------------------------------------------------------------- Calendrier, notes, et grilles simples
static void calendarPage(const View& v, const Rect& r)
{
    const float x = r.x + PAD, w = std::min(860.0f, r.w - 2 * PAD);
    float y = scrollBegin(Calendar, r);
    std::string day;
    for (size_t i = 0; i < v.list.rows.size(); i++) {
        const ListRow& k = v.list.rows[i];
        const size_t dot = k.sub.find(" · ");
        std::string when = k.sub.substr(0, dot), place = dot == std::string::npos ? "" : k.sub.substr(dot + 4), hour;
        const size_t sp = when.rfind(' ');
        if (sp != std::string::npos && when.find(':', sp) != std::string::npos) {
            hour = when.substr(sp + 1);
            when.erase(sp);
        }
        if (when != day) {
            day = when;
            label(day, x, y + 16, Title, T.text);
            y += 40;
        }
        const Rect c = {x, y, w, 60};
        cardButton(c, act(Action::Row, i));
        round(x + 12, y + 12, 4, 36, 2, T.accent);
        label(hour.empty() ? "Journée" : hour, x + 30, y + 30, Body, T.accent);
        label0(fit0(k.title, w - 130, Body), x + 110, y + (place.empty() ? 30 : 21), Body, T.text);
        if (!place.empty()) label(fit(place, w - 130, Small), x + 110, y + 42, Small, T.sub);
        y += 70;
    }
    scrollEnd(Calendar, r, y + 10);
}
static void notesPage(const View& v, const Rect& r)
{
    static const Color PAPERS[] = {rgb(0xFF, 0xE0, 0x82), rgb(0xB9, 0xE8, 0xC8), rgb(0xBF, 0xDC, 0xFB), rgb(0xFB, 0xC9, 0xD6)};
    const float x = r.x + PAD, w = r.w - 2 * PAD, h = 158;
    float y = scrollBegin(Notes, r), cw;
    const int n = columns(w, 165, 12, cw);
    for (size_t i = 0; i <= v.list.rows.size(); i++) {
        const Rect c = {x + (i % n) * (cw + 12), y + (int)(i / n) * (h + 12), cw, h};
        if (!i) {
            const bool on = cardButton(c, act(Action::ListButton), 14);
            icon(I_ADD, c.x + cw / 2, c.y + h / 2 - 12, 32, on ? T.accent : T.sub);
            label("Nouvelle note", c.x + cw / 2, c.y + h / 2 + 24, Body, T.sub, Center);
            continue;
        }
        const Color p = PAPERS[(i - 1) % 4];
        const bool on = hit(c, act(Action::Row, i - 1));
        round(c.x, c.y, c.w, c.h, 14, on ? mix(p, WHITE, 0.35f) : p);
        para0(v.list.rows[i - 1].title, c.x + 18, c.y + 18, cw - 36, Body, INK, 21, 5);
        if (on) iconButton(c.x + cw - 24, c.y + h - 24, 15, I_TRASH, 20, INK, act(Action::RowLong, i - 1), mix(p, BLACK, 0.12f));
    }
    scrollEnd(Notes, r, y + (int)((v.list.rows.size() + n) / n) * (h + 16) + 10);
}
static void tilesPage(const View& v, const Rect& r)  // Ambiance
{
    const float x = r.x + PAD, w = r.w - 2 * PAD;
    float y = scrollBegin(Sounds, r), cw;
    if (!v.list.rows.empty()) {
        const ListRow& k = v.list.rows[0];
        const Rect c = {x, y, std::min(460.0f, w), 60};
        cardButton(c, act(Action::Row, 0));
        icon(I_TIMER, x + 30, y + 30, 24, T.accent);
        label(k.title, x + 58, y + 30, Body, T.text);
        label(k.sub, c.x + c.w - 18, y + 30, Body, T.accent, Right);
        y += 80;
    }
    const int n = columns(w, 210, 16, cw);
    const float h = std::floor(cw * 0.62f);
    for (size_t i = 1; i < v.list.rows.size(); i++) {
        const ListRow& k = v.list.rows[i];
        const Rect c = {x + ((i - 1) % n) * (cw + 16), y + (int)((i - 1) / n) * (h + 16), cw, h};
        const bool now = v.music && v.song == k.title, on = hit(c, act(now ? Action::PlayPause : Action::Row, i));
        const auto& t = TINTS[(i * 5 + 0) % 8];
        roundGrad(c.x, c.y, cw, h, 16, on ? mix(t[0], WHITE, 0.12f) : t[0], t[1]);
        icon(k.icon, c.x + cw / 2, c.y + h / 2 - 12, 40, rgb(255, 255, 255, 230));
        label(k.title, c.x + cw / 2, c.y + h - 26, Body, WHITE, Center);
        if (now) {
            disc(c.x + cw - 26, c.y + 26, 16, WHITE);
            icon(v.music == 3 ? I_PLAY : I_PAUSE, c.x + cw - 26, c.y + 26, 20, t[1]);
        }
    }
    scrollEnd(Sounds, r, y + (int)((v.list.rows.size() + n - 2) / n) * (h + 16) + 10);
}
static void gridPage(const View& v, const Rect& r)  // Routines, Skills, Découvrir
{
    const float x = r.x + PAD, w = r.w - 2 * PAD, h = 76;
    float y = scrollBegin(s_page, r), cw;
    const int n = columns(w, 270, 14, cw);
    int col = 0;
    bool ideas = false;
    for (size_t i = 0; i < v.list.rows.size(); i++) {
        const ListRow& k = v.list.rows[i];
        if (s_page == Skills && !ideas && k.sub.compare(0, 10, "Suggestion") == 0) {
            if (i) y += h + 14 + 12;
            label("Suggestions", x, y + 12, Title, T.text);
            y += 40;
            col = 0;
            ideas = true;
        }
        bool have = false;  // déjà activée : pas la peine de la proposer
        for (size_t j = 0; ideas && j < i; j++) have = have || v.list.rows[j].title == k.title;
        if (have) continue;
        if (col == n) {
            col = 0;
            y += h + 14;
        }
        const Rect c = {x + col++ * (cw + 14), y, cw, h};
        if (!seen(y, h)) continue;
        const bool on = cardButton(c, act(Action::Row, i));
        round(c.x + 14, c.y + 16, 44, 44, 12, T.soft);
        icon(k.icon, c.x + 36, c.y + 38, 24, T.accent);
        const float tw = cw - 72 - (on ? 40 : 16);
        const bool own = s_page == Routines || (s_page == Skills);
        if (own) label0(fit0(k.title, tw, Body), c.x + 72, c.y + (k.sub.empty() ? 38 : 28), Body, T.text);
        else label(fit(k.title, tw, Body), c.x + 72, c.y + (k.sub.empty() ? 38 : 28), Body, T.text);
        const std::string sub = ideas ? std::string("À découvrir") : k.sub == "Toucher pour lancer" ? std::string("Cliquer pour lancer") : k.sub;
        if (!sub.empty()) label(fit(sub, tw, Small), c.x + 72, c.y + 50, Small, T.sub);
        if (on) icon(s_page == Skills || s_page == SkillPage ? I_RIGHT : I_PLAY, c.x + cw - 28, c.y + 38, 20, T.accent);
    }
    scrollEnd(s_page, r, y + h + 24);
}

// ---------------------------------------------------------------- Réglages
static void devicesPage(const View& v, const Rect& r)
{
    const float x = r.x + PAD, w = std::min(760.0f, r.w - 2 * PAD);
    float y = scrollBegin(Devices, r);
    y += para("Choisis l'appareil qui répond quand tu parles ou quand tu écris.", x, y, w, Body, T.sub, 22) + 14;
    for (size_t i = 0; i < v.devices.size(); i++, y += 74) {
        const bool sel = (int)i == v.sel, on = hit({x, y, w, 64}, act(Action::Select, i));
        panel({x, y, w, 64}, 14, sel ? T.soft : lift(T.card, on));
        icon(i ? I_SPEAKER : 0xe30a, x + 32, y + 32, 24, sel ? T.accent : T.sub);
        label(fit(v.devices[i].name, w - 120, Body), x + 64, y + 23, Body, v.devices[i].online ? T.text : T.sub);
        label(fit(v.devices[i].sub, w - 120, Small), x + 64, y + 43, Small, T.sub);
        if (sel) icon(I_CHECK, x + w - 32, y + 32, 24, T.accent);
    }
    scrollEnd(Devices, r, y + 10);
}
static bool s_phone = false;  // fenêtre du QR code de la télécommande
static void phoneModal()
{
    const std::string link = remote::link(), bad = remote::error(), wall = remote::firewall();
    const Rect r = modal(740, 474);
    hit({0, 0, W, H}, [](Action&) { s_phone = false; });
    hit(r, [](Action&) {});
    s_cursor = window::Arrow;
    iconButton(r.x + r.w - 34, r.y + 34, 17, I_CLOSE, 20, T.text, [](Action&) { s_phone = false; }, T.card2);
    label("Relier un téléphone", r.x + 30, r.y + 36, Title, T.text);
    static std::string made;
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
    if (link != made && !link.empty()) {
        uint8_t tmp[sizeof(qr)];
        if (qrcodegen_encodeText(link.c_str(), tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 10, qrcodegen_Mask_AUTO, true)) made = link;
    }
    const float side = 256, qx = r.x + 30, qy = r.y + 72;
    round(qx, qy, side, side, 18, WHITE);
    if (!link.empty() && made == link && bad.empty()) {
        const int n = qrcodegen_getSize(qr);
        const float m = (side - 36) / n;
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++)
                if (qrcodegen_getModule(qr, i, j)) rect(qx + 18 + i * m, qy + 18 + j * m, m + 0.3f, m + 0.3f, BLACK);
    } else icon(0xe88e, qx + side / 2, qy + side / 2, 60, RED);
    const bool there = remote::watching();
    label(fit(!bad.empty() ? bad : link.empty() ? "Pas de réseau." : there ? "Téléphone connecté" : "En attente d'un téléphone...", side, Body), qx + side / 2, qy + side + 24, Body, there ? T.accent : T.sub, Center);
    if (remote::addresses() > 1) {
        const std::string t = "Essayer une autre adresse";
        const float bw = std::min(side, buttonW(t, 0));
        button({qx + (side - bw) / 2, qy + side + 40, bw, 32}, t, 0, Ghost, [](Action&) { remote::otherAddress(); });
    }
    const float x = qx + side + 30, w = r.x + r.w - 30 - x;
    float y = qy + 8;
    auto say = [&](const char* t, Color c) {
        for (auto& l : wrap(t, w, Body)) {
            text(l, x, y, Body, c);
            y += 21;
        }
        y += 8;
    };
    say("1. Mets le téléphone sur le même Wi-Fi que le PC (pas le réseau invité).", T.text);
    say("2. Scanne le code avec l'appareil photo et ouvre la page.", T.text);
    say("Sans QR code : dans l'application ou le navigateur du téléphone, tape", T.sub);
    panel({x, y, w, 66}, 14, T.card);
    label("Adresse", x + 16, y + 20, Small, T.sub);
    label0(remote::address(), x + 16, y + 44, Body, T.text);
    label("Code", x + w * 0.62f, y + 20, Small, T.sub);
    label0(remote::pairCode(), x + w * 0.62f, y + 44, Body, T.accent);
    y += 84;
    say(wall.empty() ? "Le téléphone ne trouve pas le PC ? Windows le bloque sûrement :" : wall.c_str(), wall.empty() ? T.sub : T.accent);
    button({x, y, buttonW("Débloquer le pare-feu", 0), 36}, "Débloquer le pare-feu", 0, Normal, [](Action&) { remote::openFirewall(); });
    const float by = r.y + r.h - 58;
    const float b1 = buttonW("Nouvelle clé", 0), b2 = buttonW("Terminé", 0) + 20;
    button({r.x + r.w - 30 - b2, by, b2, 40}, "Terminé", 0, Primary, [](Action&) { s_phone = false; });
    button({r.x + r.w - 40 - b2 - b1, by, b1, 40}, "Nouvelle clé", 0, Normal, [](Action&) { remote::newKey(); });
}
static void settingsPage(const View& v, const Rect& r)
{
    const Prefs& p = v.prefs;
    const float x = r.x + PAD, w = std::min(820.0f, r.w - 2 * PAD), h = 56;
    float y = scrollBegin(SettingsPage, r);
    int left = 0;
    auto group = [&](const char* name, int rows) {
        label(name, x + 2, y + 10, Small, T.sub);
        y += 28;
        panel({x, y, w, rows * h}, 16, T.card);
        left = rows;
    };
    auto row = [&](const std::string& name, const std::string& help, Fn fn, float room = 0) {  // room : place prise à droite
        const bool on = fn && hit({x, y, w, h}, std::move(fn));
        if (on) round(x + 4, y + 4, w - 8, h - 8, 12, T.card2);
        const float tw = w - 44 - (room > 0 ? room : fn ? std::min(170.0f, w * 0.36f) : 120);
        label(fit(name, tw, Body), x + 20, y + (help.empty() ? 28 : 19), Body, T.text);
        if (!help.empty()) label(fit(help, tw, Small), x + 20, y + 38, Small, T.sub);
        const float at = y + h / 2;
        y += h;
        if (--left) rect(x + 20, y, w - 40, 1, T.line);
        else y += 26;
        return at;
    };
    const float rx = x + w - 20;
    auto flip = [&](const char* name, const char* help, bool on, Action::Kind k, int arg = 0) {
        const bool hot = over({x, y, w, h});
        toggle(rx - 44, row(name, help, act(k, arg)), on, hot, name);
    };
    auto value = [&](const std::string& name, const std::string& help, const std::string& val, Fn fn) {
        const float cy = row(name, help, std::move(fn));
        label(fit(val, std::min(150.0f, w * 0.34f), Body), rx - 24, cy, Body, T.sub, Right);
        icon(I_RIGHT, rx - 8, cy, 20, T.sub);
    };
    group("COMPTE", 7);
    value("Compte utilisé", "", v.profile.empty() ? "Aucun" : v.profile, act(Action::SwitchProfile));
    value(v.linked ? "Connexion, clé vocale et calendrier" : "Relier mon compte Amazon", "La page s'ouvre dans ton navigateur", "Ouvrir", act(Action::Link));
    value("Synchroniser avec ma 3DS", "Sur la 3DS, appuie sur SELECT pour voir le code", "Saisir le code", act(Action::PcSync));
    value("Photo du compte", "Chaque clic propose la photo suivante de ton dossier Images", "Changer", act(Action::ProfilePhoto));
    value("Abonnement Prime", "Voir ou gérer l'abonnement sur le site d'Amazon", "Ouvrir", act(Action::ProfilePrime));
    {
        const std::vector<std::string> names = {"Jamais", "Si plusieurs", "Toujours"};
        float sw = 8;
        for (auto& n : names) sw += wid(n, Body) + 28;
        const float cy = row(w < 480 ? "Au départ" : "Choix du compte au démarrage", "", nullptr, sw);
        segments(rx - sw, cy - 19, names, p.pick, [](int i) { return act(Action::PickAccount, i + 1); });
    }
    value("Appareil qui répond", "", v.devices.empty() ? "Aucun" : v.devices[v.sel].name, go(Devices));
    group("TÉLÉPHONE", remote::on() ? 2 : 1);
    {
        const bool on = remote::on(), hot = over({x, y, w, h});
        toggle(rx - 44, row("Télécommande", "Pilote ALXamz depuis ton téléphone, sur le même Wi-Fi", [=](Action&) { remote::enable(!on); s_phone = !on; }), on, hot, "tel");
        if (on) value("Relier un téléphone", remote::watching() ? "Téléphone connecté" : "", "QR code", [](Action&) { s_phone = true; });
    }
    group("VOIX", 4 + (v.extra.empty() ? 0 : 1));
    flip("Mot magique « Alexa »", "Le PC écoute, sans rien envoyer tant que tu n'as pas dit « Alexa »", p.wake, Action::ToggleWake);
    {
        float sw = 8;
        for (auto n : {"Faible", "Normale", "Forte"}) sw += wid(n, Body) + 28;
        const float cy = row("Sensibilité", "", nullptr, sw);
        segments(rx - sw, cy - 19, {"Faible", "Normale", "Forte"}, p.sens, [](int i) { return act(Action::Sens, i + 1); });
    }
    flip("Continuer la conversation", "Rouvre le micro quand Alexa pose une question", p.follow, Action::Follow);
    if (!v.extra.empty()) value(v.extra[0].first, "", v.extra[0].second, act(Action::Extra, 0));
    auto choice = [&](const char* name, const char* help, const std::vector<std::string>& names, int sel, Action::Kind k, bool demo) {
        float sw = 8;
        for (auto& n : names) sw += wid(n, Body) + 28;
        const float cy = row(name, w < 480 ? "" : help, nullptr, sw);
        segments(rx - sw, cy - 19, names, sel, [=](int i) { return [=](Action& a) { a.kind = k; a.arg = i + 1; if (demo) s_demo = s_now + 4000; }; });
    };
    flip("Voix d'Alexa", "Si tu la coupes, elle répond seulement par écrit", p.speech, Action::Speech);
    group("SON", 6 + p.speakers);
    auto level = [&](const char* name, const char* help, int id, int now, Action::Kind k) {
        const float sw = std::min(210.0f, w * 0.4f), cy = row(name, help, nullptr, sw + 60);
        const float q = slider(id, {rx - 60 - sw, cy - 14, sw, 28}, now / 100.0f, [=](float f, Action& a) { a.kind = k; a.arg = (int)(f * 100 + 0.5f); });
        label(std::to_string((int)(q * 100 + 0.5f)) + " %", rx, cy, Body, T.sub, Right);
    };
    level("Volume", "", 4, p.volume, Action::Volume);
    level("Volume de la musique", "Par rapport à la voix d'Alexa", 6, p.music, Action::MusicVolume);
    choice("Sortie audio", "5.1 : pour six vraies enceintes", {"Stéréo", "5.1"}, p.speakers, Action::Speakers, false);
    if (p.speakers) {
        static const char* WHERE[] = {"Avant gauche", "Avant droite", "Centre", "Caisson de basses", "Arrière gauche", "Arrière droite"};
        const int now = audio::testing(), has = audio::speakers();
        const float bw = buttonW("Tester", 0), cy = row("Test des enceintes", now >= 0 ? WHERE[now] : has && has < 6 ? "Windows est en stéréo : Panneau Son, Configurer" : "Un son dans chacune, à tour de rôle", nullptr, bw + 10);
        if (now >= 0) s_anim = true;
        button({rx - bw, cy - 18, bw, 36}, "Tester", 0, Normal, [](Action&) { audio::testSpeakers(); });
    }
    choice("5.1 virtuel", p.speakers ? "Sans effet avec la sortie 5.1" : "Pour la musique, au casque", {"Non", "Léger", "Moyen", "Fort"}, p.surround, Action::SoundMode, false);
    choice("Sonnerie", "Pour les minuteurs et les alarmes", {"Classique", "Douce", "Carillon", "Insistante"}, p.ring, Action::Ring, false);
    flip("Petits sons", "", p.sounds, Action::Sounds);
    group("PERSONNALISATION", 9 + (v.extra.size() > 4 ? 1 : 0));
    {
        static const char* NAMES[] = {"Auto", "Français", "English", "Español", "Deutsch", "Italiano"};
        value("Langue", "Alexa, elle, répond en français", NAMES[p.lang % 6], act(Action::Language));
    }
    if (v.extra.size() > 4) value("Taille de l'affichage", "", v.extra[4].second, act(Action::Extra, 4));
    {
        float sw = 8;
        for (auto n : {"Sombre", "Clair"}) sw += wid(n, Body) + 28;
        const float cy = row("Thème", "", nullptr);
        const bool light = p.light;
        segments(rx - sw, cy - 19, {"Sombre", "Clair"}, light, [=](int i) { return i == (int)light ? Fn([](Action&) {}) : act(Action::Theme); });
    }
    {
        const float cy = row("Couleur", "", nullptr);
        for (int i = 0; i < 5; i++) {
            const float cx = rx - 14 - (4 - i) * 36;
            const bool on = hit({cx - 16, cy - 16, 32, 32}, act(Action::Accent, i + 1));
            if (i == p.accent % 5 || on) {
                arc(cx, cy, 15, 2, 1, i == p.accent % 5 ? T.text : T.sub);
            }
            disc(cx, cy, 11, ACCENTS[i]);
        }
    }
    {
        const float sw = std::min(210.0f, w * 0.4f), cy = row("Effet verre", "Transparence des panneaux", nullptr, sw + 60);
        const float q = slider(5, {rx - 60 - sw, cy - 14, sw, 28}, p.glass / 100.0f, [](float k, Action& a) { a.kind = Action::Glass; a.arg = (int)(k * 100 + 0.5f) + 1; });
        label(std::to_string((int)(q * 100 + 0.5f)) + " %", rx, cy, Body, T.sub, Right);
    }
    choice("Fond", "", {"Aurore", "Vif", "Uni"}, p.backdrop, Action::Backdrop, false);
    choice("Animation de la voix", "Quand tu parles et quand Alexa répond", {"Onde", "Orbe", "Discrète"}, p.voice, Action::VoiceFx, true);
    flip("Photos au repos", "Après une minute, tes photos s'affichent en grand avec l'heure", p.photos, Action::Photos);
    {
        const bool on = window::fullscreen(), hot = over({x, y, w, h});
        toggle(rx - 44, row("Plein écran", "Touche F11", [](Action&) { window::toggleFullscreen(); }), on, hot, "plein");
    }
    if (v.extra.size() > 1) flip("Toujours au premier plan", "", v.extra[1].second == "Oui", Action::Extra, 1);
    if (v.extra.size() > 3) {
        group("WINDOWS", 3);
        flip("Rester en arrière-plan", "Fermer la fenêtre laisse ALXamz près de l'horloge", v.extra[2].second == "Oui", Action::Extra, 2);
        flip("Lancer avec Windows", "ALXamz démarre en même temps que le PC", v.extra[3].second == "Oui", Action::Extra, 3);
        const float cy = row("Parler depuis n'importe quel programme", "", nullptr, 170);
        label("Ctrl + Alt + Espace", rx, cy, Body, T.sub, Right);
    }
    group("AVANCÉ", 2 + (v.linked ? 1 : 0));
    flip("Images et infos d'Internet", "Fiches Wikipédia et météo quand Alexa n'en envoie pas", p.cards, Action::Cards);
    value("Diagnostic", "Détail de la dernière demande à Alexa", "Voir", act(Action::Diagnostic));
    if (v.linked) {
        const std::string t = v.confirmUnlink ? "Confirmer" : "Déconnecter";
        const float cy = row("Déconnecter ce compte", v.confirmUnlink ? "Clique encore pour confirmer" : "", nullptr), bw = buttonW(t, 0);
        button({rx - bw, cy - 18, bw, 36}, t, 0, v.confirmUnlink ? Danger : Normal, act(Action::Unlink));
    }
    label("ALXamz, non officiel - " + v.build, x + 2, y + 2, Small, T.sub);
    scrollEnd(SettingsPage, r, y + 26);
}

// ---------------------------------------------------------------- Écrans pleins : comptes et liaison
static void chooser(const View& v)
{
    const int n = v.profiles.size();
    const float R = n > 5 ? 46 : 60, gap = R * 2 + 48, cx = W / 2;
    const int per = std::max(1, std::min(n + 1, (int)((W - 80) / gap))), rows = (n + per) / per;
    float y = std::max(40.0f, H / 2 - 110 - rows * (R + 36));
    ring(cx, y + 22, 22, 0.1f + 0.08f * std::sin(s_t * 1.6f));
    label(n ? "Qui utilise Alexa ?" : "Bienvenue dans ALXamz", cx, y + 78, Big, T.text, Center);
    label(n ? "Choisis un compte" : "Relie un compte Amazon, ou récupère ceux de ta 3DS.", cx, y + 112, Body, T.sub, Center);
    y += 150;
    for (int i = 0; i <= n; i++) {
        const int line = i / per, in = std::min(per, n + 1 - line * per);
        const float x = cx - (in - 1) * gap / 2 + (i % per) * gap, cy = y + R + line * (2 * R + 72);
        const bool on = hit({x - gap / 2 + 6, cy - R - 8, gap - 12, 2 * R + 64}, act(i < n ? Action::ChooseProfile : Action::AddProfile, i));
        if (on || (i == v.cursor && n)) arc(x, cy, R + 6, 3, 1, on ? T.accent : T.card2);
        if (i < n) avatar(v.profiles[i], x, cy, R);
        else {
            disc(x, cy, R, T.card2);
            icon(I_ADD, x, cy, 40, on ? T.accent : T.text);
        }
        label(fit(i < n ? v.profiles[i].name : "Ajouter", gap - 8, Body), x, cy + R + 24, Body, on ? T.text : T.sub, Center);
        if (i < n) primeTag(v.profiles[i].prime, x, cy + R + 49);
    }
    y += rows * (2 * R + 72) + 16;
    const std::string t = "Importer les comptes de ma 3DS";
    const float bw = buttonW(t, 1);
    button({cx - bw / 2, y, bw, 44}, t, I_SYNC, n ? Normal : Primary, act(Action::PcSync));
    if (!v.profile.empty())
        for (int i = 0; i < n; i++)
            if (v.profiles[i].name == v.profile) {
                iconButton(W - 40, 40, 19, I_CLOSE, 24, T.text, act(Action::ChooseProfile, i), T.card);
                break;
            }
}
static void linkModal(const View& v)
{
    const Rect r = modal(520, 330);
    const float cx = r.x + r.w / 2;
    ring(cx, r.y + 52, 22, 0.3f + 0.3f * std::sin(s_t * 4));
    s_anim = true;
    label("Continue dans ton navigateur", cx, r.y + 104, Title, T.text, Center);
    float y = r.y + 134;
    for (auto& l : wrap("Une page vient de s'ouvrir. Suis les étapes pour te connecter : ALXamz ne voit jamais ton mot de passe. Cette fenêtre se fermera toute seule.", r.w - 90, Body)) {
        text(l, cx, y, Body, T.sub, Center);
        y += 22;
    }
    const size_t c = v.link.rfind(':');
    const std::string url = "http://127.0.0.1" + (c == std::string::npos || c < 6 ? ":8080" : v.link.substr(c));
    const float bw = (r.w - 70) / 2;
    button({r.x + 30, r.y + r.h - 72, bw, 44}, "Annuler", 0, Normal, act(Action::CloseLink));
    button({r.x + 40 + bw, r.y + r.h - 72, bw, 44}, "Rouvrir la page", I_LINK, Primary, [=](Action&) { window::openUrl(url); });
}

// ---------------------------------------------------------------- Assemblage

static float s_grow = 0;           // panneau agrandi
static void header(const View& v, const Rect& r, const std::string& title, Fn close, bool sub)
{
    const float cy = r.y + 33;
    float left = r.x + 18, right = r.x + r.w - 18;
    iconButton(right - 17, cy, 17, I_CLOSE, 20, T.text, std::move(close), T.card2);
    right -= 44;
    if (r.w < W - 130 && s_center) {
        iconButton(right - 17, cy, 17, 0xf1ce, 18, T.sub, [](Action&) { s_grow = 1; });
        right -= 40;
    } else if (s_grow > 0) {
        iconButton(right - 17, cy, 17, 0xf1cf, 18, T.sub, [](Action&) { s_grow = 0; });
        right -= 40;
    }
    if (sub) {
        iconButton(left + 17, cy, 17, I_LEFT, 24, T.text, [](Action&) { back(); }, T.card2);
        left += 44;
    }
    if (!s_center) {  // la conversation est cachée : micro et champ ici
        if (!s_say.text.empty() || v.recording || r.w > 720) {
            const float w = std::min(300.0f, (right - left) * 0.6f);
            composer(v, {right - w, cy - 19, w, 38}, false);
            right -= w + 10;
        } else {
            iconButton(right - 17, cy, 17, v.speaking || v.ringing ? I_STOP : I_MIC, 20, T.onAccent, nullptr, T.accent);
            hit({right - 34, cy - 17, 34, 34}, act(v.speaking || v.ringing ? Action::StopSound : Action::MicDown), true);
            right -= 44;
        }
    }
    const float tw = wid(title, Title), mid = r.x + r.w / 2;
    if (mid - tw / 2 > left + 6 && mid + tw / 2 < right - 6) label(title, mid, cy, Title, T.text, Center);
    else label(fit(title, right - left - 12, Title), left + 6, cy, Title, T.text);
    rect(r.x + 1, r.y + 65, r.w - 2, 1, T.card);
}
static void weatherPage(const View& v, const Rect& r)
{
    if (!v.forecast) return nothing(r, I_SUN, v.city.empty() ? "Quelle est ta ville ?" : "", v.list.loading ? "Chargement…" : v.city.empty() ? "Choisis-la avec le bouton au-dessus : les prévisions s'afficheront ici, et Alexa s'en servira pour ses fiches." : "Prévisions inaccessibles. Vérifie la connexion ou le nom de la ville.");
    const Forecast& f = *v.forecast;
    const float x = r.x + PAD, w = r.w - 2 * PAD;
    float y = scrollBegin(Weather, r);
    const Color top = f.icon == I_SUN ? rgb(0x3B, 0x8F, 0xE8) : rgb(0x55, 0x6B, 0x8C), low = f.icon == I_SUN ? rgb(0x1D, 0x4E, 0x9E) : rgb(0x2E, 0x3C, 0x57);
    roundGrad(x, y, w, 176, 20, top, low);
    label0(fit0(f.city, w - 130, Title), x + 20, y + 30, Title, WHITE);
    label0(fit0(f.country, w - 130, Small), x + 20, y + 52, Small, rgb(255, 255, 255, 200));
    icon(f.icon, x + w - 62, y + 62, 76, WHITE);
    label(std::to_string(f.now) + "°", x + 18, y + 104, Clock, WHITE);
    label(f.label, x + 20, y + 150, Body, WHITE);
    if (!f.days.empty()) label("Max " + std::to_string(f.days[0].high) + "°   Min " + std::to_string(f.days[0].low) + "°", x + w - 20, y + 150, Body, WHITE, Right);
    y += 190;
    const std::pair<const char*, std::string> facts[] = {{"Ressenti", std::to_string(f.feels) + "°"}, {"Vent", std::to_string(f.wind) + " km/h"}, {"Humidité", std::to_string(f.humidity) + " %"}, {"Soleil", f.sunrise + " - " + f.sunset}};
    const int n = w > 560 ? 4 : 2;
    const float cw = std::floor((w - (n - 1) * 10) / n);
    for (int i = 0; i < 4; i++) {
        const Rect c = {x + (i % n) * (cw + 10), y + (i / n) * 72, cw, 62};
        round(c.x, c.y, c.w, c.h, 16, T.card);
        label(facts[i].first, c.x + 14, c.y + 20, Small, T.sub);
        label(facts[i].second, c.x + 14, c.y + 42, Body, T.text);
    }
    y += (4 / n) * 72 + 8;
    // Courbe des 24 prochaines heures
    label("Prochaines heures", x, y + 10, Title, T.text);
    y += 34;
    round(x, y, w, 168, 18, T.card);
    int lo = 100, hi = -100;
    for (auto& h : f.hours) lo = std::min(lo, h.temp), hi = std::max(hi, h.temp);
    const float step = (w - 48) / std::max<size_t>(1, f.hours.size() - 1);
    auto py = [&](float t) { return y + 88 - (hi > lo ? (t - lo) / (hi - lo) : 0.5f) * 40; };
    const Rect plot = {x, y, w, 168};
    int at = -1;
    if (over(plot)) at = std::min((int)f.hours.size() - 1, std::max(0, (int)((s_mx - x - 24) / step + 0.5f)));
    const float span = step * (f.hours.size() - 1), dot = 1 / scale();  // une colonne par pixel : ni trou ni superposition
    for (float k = 0; k <= span && f.hours.size() > 1; k += dot) {
        const size_t i = std::min(f.hours.size() - 2, (size_t)(k / step));
        const float t = f.hours[i].temp + (f.hours[i + 1].temp - f.hours[i].temp) * (k / step - i), X = std::floor((x + 24) * scale()) / scale() + k;
        grad(X, py(t), dot, y + 100 - py(t), alpha(T.accent, 90), alpha(T.accent, 0));
        disc(X, py(t), 1.5f, T.accent);
    }
    const int every = std::max(1, (int)std::ceil(44 / step));
    for (int i = 0; i < (int)f.hours.size(); i += every) {
        const auto& h = f.hours[i];
        const float X = x + 24 + i * step;
        if (at < 0) label(std::to_string(h.temp) + "°", X, py(h.temp) - 14, Small, T.text, Center);
        icon(h.icon, X, y + 114, 18, T.sub);
        label(h.rain >= 10 ? std::to_string(h.rain) + "%" : "", X, y + 133, Small, T.accent, Center);
        label(h.name, X, y + 152, Small, T.sub, Center);
    }
    if (at >= 0) {  // détail de l'heure survolée
        const auto& h = f.hours[at];
        const float X = x + 24 + at * step;
        rect(X, y + 34, 1, 68, T.sub);
        disc(X, py(h.temp), 5, T.accent);
        const std::string t = h.name + " : " + std::to_string(h.temp) + "°, " + L("pluie") + " " + std::to_string(h.rain) + " %";
        const float tw = wid(t, Small) + 22, tx = std::min(x + w - tw - 6, std::max(x + 6, X - tw / 2));
        round(tx, y + 6, tw, 26, 13, T.light ? T.text : T.solid);
        label(t, tx + 11, y + 19, Small, T.light ? WHITE : T.text);
    }
    y += 184;
    label("Cette semaine", x, y + 10, Title, T.text);
    y += 34;
    int a = 100, b = -100;
    for (auto& d : f.days) a = std::min(a, d.low), b = std::max(b, d.high);
    round(x, y, w, f.days.size() * 46 + 8.0f, 18, T.card);
    y += 4;
    for (auto& d : f.days) {
        label(d.name, x + 16, y + 23, Body, T.text);
        icon(d.icon, x + 124, y + 23, 22, T.accent);
        if (d.rain >= 10) label(std::to_string(d.rain) + "%", x + 142, y + 23, Small, T.sub);
        const float bx = x + 214, bw = w - 214 - 56, k = b > a ? bw / (b - a) : 0;
        label(std::to_string(d.low) + "°", bx - 10, y + 23, Body, T.sub, Right);
        round(bx, y + 20.5f, bw, 5, 2.5f, T.card2);
        round(bx + (d.low - a) * k, y + 20.5f, std::max(5.0f, (d.high - d.low) * k), 5, 2.5f, T.accent);
        label(std::to_string(d.high) + "°", x + w - 16, y + 23, Body, T.text, Right);
        y += 46;
    }
    label("Open-Meteo.com", x, y + 20, Small, T.sub);
    scrollEnd(Weather, r, y + 40);
}
static void appsPage(const View& v, const Rect& r)
{
    static const struct { const char *name, *help; int icon; Page page; } A[] = {{"Ambiance", "Pluie, vagues, feu…", I_WAVES, Sounds}, {"Découvrir", "Idées à essayer", 0xe87a, Discover}, {"Routines", "Celles de ton compte", I_ROUTINE, Routines}, {"Skills", "Jeux et services", I_SKILL, Skills}, {"Appareils", "Qui répond ?", I_SPEAKER, Devices}, {"Réglages", "Voix, couleurs, compte", I_GEAR, SettingsPage}};
    const float x = r.x + PAD, w = r.w - 2 * PAD, h = 112;
    float y = scrollBegin(More, r), cw;
    const int n = columns(w, 165, 10, cw);
    for (int i = 0; i < 6; i++) {
        const Rect c = {x + (i % n) * (cw + 10), y + (i / n) * (h + 10), cw, h};
        const bool on = hit(c, go(A[i].page));
        round(c.x, c.y, c.w, c.h, 16, on ? T.card2 : T.card);
        label(A[i].name, c.x + 13, c.y + 21, Body, T.text);
        label(fit(A[i].help, cw - 24, Small), c.x + 13, c.y + 41, Small, T.sub);
        icon(A[i].icon, c.x + 26, c.y + h - 26, 26, T.accent);
    }
    scrollEnd(More, r, y + (5 + n) / n * (h + 10) + 10);
    (void)v;
}

static void content(const View& v, const Rect& r)  // panneau d'une page
{
    static const char* NAMES[PageCount] = {"", "Musique", "Maison", "Minuteurs", "", "Réglages", "Appareils", "Listes", "Listes", "Routines", "Skills", "", "Découvrir", "Recettes", "Actualités", "Calendrier", "Notes", "Ambiance", "", "Maison", "Météo"};
    std::string b = v.list.button, title = NAMES[s_page];
    int ico = 0;
    Fn press = act(Action::ListButton);
    switch (s_page) {
    case House: case HomePage: ico = I_REFRESH; b = "Détecter"; break;
    case Routines: ico = I_REFRESH; break;
    case Calendar: ico = b == "Configurer" ? I_GEAR : I_REFRESH; break;
    case Skills: b = "Chercher une skill"; ico = I_IDEA; break;
    case Recipes: b = "Chercher un plat"; ico = I_IDEA; if (v.list.title != "Recettes" && !v.list.title.empty()) title = v.list.title; break;
    case Weather: b = v.city.empty() ? "Choisir ma ville" : "Changer de ville"; ico = I_EDIT; break;
    case Sounds: ico = I_STOP; break;
    case Devices: b = "Actualiser"; ico = I_REFRESH; press = act(Action::Refresh); break;
    case SkillPage: title = v.list.title; b.clear(); break;
    case RecipePage: title = v.recipe ? v.recipe->title : "Recette"; b.clear(); break;
    case More: title = s_apps ? "Plus" : "Aujourd'hui"; b.clear(); break;
    default: b.clear();
    }
    header(v, r, title, go(Home), s_page == SkillPage || s_page == RecipePage || (s_page == Devices));
    Rect in = {r.x, r.y + 80, r.w, r.h - 88};
    const bool wait = v.list.loading && s_page != Music && s_page != Timers && s_page != More && s_page != SettingsPage && s_page != Devices;
    if (!b.empty()) {
        const float w = pillW(b, ico);
        pill({in.x + PAD, in.y, w, 36}, b, ico, std::move(press));
        if (wait) dots(in.x + PAD + w + 18, in.y + 20, T.accent);
        in.y += 50;
        in.h -= 50;
    }
    if (s_page == News) {  // rubriques
        float x = in.x + PAD, y = in.y;
        for (int i = 0; i < feeds::NEWS_COUNT; i++) {
            const std::string name = feeds::NEWS[i].name;
            const float iw = pillW(name, 0);
            if (x + iw > in.x + in.w - PAD) {
                x = in.x + PAD;
                y += 42;
            }
            pill({x, y, iw, 34}, name, 0, act(Action::ListButton, i + 1), name == v.list.title);
            x += iw + 8;
        }
        in.h -= y - in.y + 50;
        in.y = y + 50;
    }
    static const std::map<int, int> ICONS = {{House, I_HOUSE}, {Lists, I_LIST}, {Routines, I_ROUTINE}, {Skills, I_SKILL}, {News, I_NEWS}, {Calendar, I_CAL}, {Recipes, I_CHEF}};
    auto ic = ICONS.find(s_page);
    if (ic != ICONS.end() && v.list.rows.empty()) {
        nothing(in, ic->second, "", v.list.loading ? "Chargement…" : v.list.empty);
        const bool link = !v.linked && s_page != News && s_page != Recipes && s_page != Calendar;
        const float w = pillW("Relier mon compte", 1);
        if (!v.list.loading && link && !v.busy) pill({in.x + (in.w - w) / 2, in.y + in.h / 2 + 50, w, 40}, "Relier mon compte", I_LINK, act(Action::Link), true);
        return;
    }
    switch (s_page) {
    case Music: return musicPage(v, in);
    case House: case HomePage: return housePage(v, in);
    case Timers: return timersPage(v, in);
    case SettingsPage: return settingsPage(v, in);
    case Devices: return devicesPage(v, in);
    case Lists: case Items: return listsPage(v, in);
    case Recipes: return picturePage(v, in, I_CHEF);
    case News: return picturePage(v, in, I_NEWS);
    case RecipePage: if (v.recipe) recipePage(v, in); return;
    case Calendar: return calendarPage(v, in);
    case Weather: return weatherPage(v, in);
    case Notes: return notesPage(v, in);
    case Sounds: return tilesPage(v, in);
    case More: return s_apps ? appsPage(v, in) : dayPanel(v, in);
    default: return gridPage(v, in);
    }
}

void draw(const View& v)
{
    static bool rang = false;
    if (v.ringing && !rang && !window::focused()) {
        std::string what = "Minuteur terminé";
        for (auto& a : v.alerts) if (a.leftMs <= 0 && a.label != "Minuteur") what = a.label;
        window::notify(what, "Dis « Alexa, stop » ou ouvre ALXamz pour arrêter la sonnerie.");
    }
    rang = v.ringing;
    if (window::hidden()) return end();  // en arrière-plan : rien à dessiner
    theme(v.prefs);
    window::setTheme(!v.prefs.light, T.bg);
    W = viewW();
    H = viewH();
    s_now = platform::nowMs();
    s_t = (s_now % 1000000) / 1000.0f;
    window::mouse(s_mx, s_my);
    s_hits.clear();
    s_areas.clear();
    s_clips.clear();
    s_tip.clear();
    s_cursor = window::Arrow;
    s_anim = v.recording || v.speaking || v.ringing || v.busy || v.music == 1 || s_pressed;
    s_levels.push_back(v.level);
    if (s_levels.size() > 200) s_levels.pop_front();
    // Changement de page, de fiche ou de thème : fondu depuis l'image précédente, et léger glissement.
    static std::string scene, frame;
    static Rect fade = {0, 0, 0, 0}, shownAt = {0, 0, 0, 0}, wasAt = {0, 0, 0, 0};
    static bool leaving = false;  // où fondre ; place du panneau à l'image précédente
    // Ce qui change tout l'écran d'un coup ; le reste ne concerne que le panneau.
    const std::string whole = std::string(v.choosing ? "c" : "") + (v.linking ? "l" : "") + (s_page == HomePage ? "h" : "") + (v.prefs.light ? "j" : "") + std::to_string(v.prefs.backdrop) + std::to_string(lang::current()) + (s_center ? "" : "x");
    static std::vector<uint32_t> before;
    static long long since = 0;
    const std::string now = std::to_string(s_page) + (s_apps ? "+" : "") + (v.choosing ? "c" : "") + (v.linking ? "l" : "") + (v.lyricsOn && v.music ? "p" : "") + (s_grow > 0 ? "g" : "") + (v.prefs.light ? "j" : "") + std::to_string(v.prefs.backdrop) + std::to_string(lang::current()) + (v.card ? v.card->title + v.card->sub : "");
    if (now != scene && !scene.empty()) {
        before = surface.px;
        since = s_now;
        fade = whole != frame ? Rect{0, 0, W, H} : shownAt;
        leaving = whole == frame && shownAt.w > 0 && s_page == Home && !v.card && !(v.lyricsOn && v.music);
        wasAt = shownAt;
    }
    scene = now;
    frame = whole;
    const float open = std::min(1.0f, (s_now - since) / 260.0f);
    s_move = (1 - open) * (1 - open) * (1 - open);
    if (open < 1) s_anim = true;
    keepPicture(v);
    unclip();
    aurora(T.bg, T.glow1, T.glow2, T.glow3);
    feel(v);
    window::edit(v.choosing || v.linking ? nullptr : &s_say);

    // Au repos depuis une minute : photo du dossier Images en plein écran, avec l'heure. Le moindre geste la referme.
    static float ox, oy;
    static long long moved = 0;
    if (!moved || ox != s_mx || oy != s_my || s_pressed || s_anim || v.card || v.music || v.linking || v.choosing || !s_say.text.empty() || s_page == RecipePage || (!s_log.empty() && s_now - s_log.back().at < 60000)) moved = s_now;
    ox = s_mx;
    oy = s_my;
    if (v.pic[8] && s_now - moved > REST) {
        imageIn(v.pic[8], 0, 0, W, H, 0, true);
        grad(0, H - 220, W, 110, rgb(0, 0, 0, 0), rgb(0, 0, 0, 90));
        grad(0, H - 110, W, 110, rgb(0, 0, 0, 90), rgb(0, 0, 0, 190));
        label(v.clock, 44, H - 92, Clock, WHITE);
        label(v.date, 48, H - 40, Title, WHITE);
        float y = H - 44;
        for (size_t i = 0; i < v.alerts.size() && i < 3; i++, y -= 30) label(v.alerts[i].label + "  " + clockText(v.alerts[i].leftMs), W - 44, y, Title, WHITE, Right);
        if (!v.nextEvent.empty()) label0(fit0(v.nextEvent, W * 0.45f, Body), W - 44, y, Body, WHITE, Right);
        hit({0, 0, W, H}, [](Action&) { moved = s_now; }, true);
    } else if (v.choosing && !v.linking) chooser(v);
    else {
        s_blocked = v.linking || s_page == HomePage;
        const float bar = v.music ? 86 : 0, body = H - bar;
        // Le panneau de droite : une fiche, les paroles, ou la page ouverte.
        const bool lyrics = v.lyricsOn && v.music, any = v.card || lyrics || s_page != Home;
        const bool big = !v.card && !lyrics && (s_page == Music || s_page == News || s_page == Recipes || s_page == RecipePage || s_page == SettingsPage || s_page == Lists || s_page == Items);
        const float full = W - 100, small = 396;
        float pw = big ? std::min(760.0f, std::max(small, W * 0.5f)) : small;
        if (W - pw - 8 < 520) pw = small;
        s_center = !any || (W - pw - 8 >= 520 && !s_grow);
        if (any && !s_center) pw = full;
        if (!any) s_grow = 0;
        // Le panneau arrive du bord et la conversation se resserre en même temps.
        static float edge = -1;
        static long long tick = 0;
        const float goal = any ? W - pw - 8 : W + 12, dt = std::min(0.05f, (s_now - tick) / 1000.0f);
        tick = s_now;
        if (edge < 0 || !s_center || std::fabs(goal - edge) < 0.7f || std::fabs(goal - edge) > W) edge = goal;
        else {
            edge += (goal - edge) * (1 - std::exp(-dt * 15));
            s_anim = true;
        }
        const float slide = any && std::fabs(goal - edge) < 60 ? 22 * s_move : 0;
        const Rect side = {std::floor(edge + slide), 8, pw, body - 16};
        const float right = std::min(W, edge);
        shownAt = any ? Rect{side.x, side.y, W - side.x, side.h} : Rect{0, 0, 0, 0};
        sidebar(v, body);
        if (s_center) {
            topBar(v, right);
            const float left = 88;
            Rect mid = {left, 66, right - left, body - 66};
            if (W > 900) {  // sans panneau : bien au milieu de la fenêtre
                const float part = std::min(1.0f, std::max(0.0f, (W + 12 - edge) / 404));
                mid.w = std::floor((W - 2 * left) + ((right - left) - (W - 2 * left)) * part);
            }
            push(mid);
            homePage(v, mid);
            pop();
        }
        if (any) {
            glass(side, 22);
            push(side);
            if (v.card) {
                header(v, side, v.card->kind == Card::Weather ? "Météo" : s_page == News ? "Article" : s_page == SettingsPage ? "Détail" : "Résultat", act(Action::CloseCard), false);
                cardPanel(v, {side.x, side.y + 66, side.w, side.h - 74});
            } else if (lyrics) {
                header(v, side, "Paroles", act(Action::Lyrics), false);
                lyricsPanel(v, {side.x, side.y + 66, side.w, side.h - 74});
            } else content(v, side);
            pop();
        }
        // Fermeture : l'ancien panneau repart vers le bord.
        if (any) leaving = false;
        if (leaving) {
            if (edge < W && !before.empty()) slideOut(before, wasAt.x, wasAt.y, wasAt.w, wasAt.h, 22, wasAt.x + (edge - (wasAt.x)));
            else leaving = false;
        }
        if (v.music) playerBar(v, {8, body, W - 16, bar - 8});
        // Sonnerie, ou petit message
        if (v.ringing) {
            std::string what = "Minuteur terminé";
            for (auto& a : v.alerts) if (a.leftMs <= 0) { what = a.label == "Minuteur" ? "Minuteur terminé" : a.label; break; }
            const Rect t = {std::floor(W / 2 - 200), 16, 400, 64};
            shadow(t, 32);
            hit(t, [](Action&) {});
            round(t.x, t.y, t.w, t.h, 32, mix(RED, WHITE, 0.08f + 0.08f * std::sin(s_t * 8)));
            icon(I_ALARM, t.x + 38 + 2 * std::sin(s_t * 30), t.y + 32, 28, WHITE);
            label(fit(what, 200, Title), t.x + 66, t.y + 32, Title, WHITE);
            const Rect b = {t.x + t.w - 114, t.y + 14, 98, 36};
            hit(b, act(Action::StopSound));
            round(b.x, b.y, b.w, b.h, 18, WHITE);
            label("Arrêter", b.x + 49, b.y + 18, Body, RED, Center);
        } else if (s_now < s_toastUntil && (!s_center || s_toastAlways) && !v.linking) {
            const Lines l = wrap(s_toast, 420, Body);
            const int n = std::min<int>(5, l.size());
            float tw = 0;
            for (int i = 0; i < n; i++) tw = std::max(tw, wid(l[i], Body));
            const Rect t = {std::floor((W - tw - 74) / 2), body - 28 - (n * 22 + 24), tw + 74, n * 22 + 24.0f};
            shadow(t, 20);
            hit(t, [](Action&) { s_toastUntil = 0; });
            round(t.x, t.y, t.w, t.h, 20, T.solid);
            if (s_toastBad) icon(0xe88e, t.x + 28, t.y + t.h / 2, 20, T.accent);
            else ring(t.x + 28, t.y + t.h / 2, 10, 0);
            for (int i = 0; i < n; i++) text(i == n - 1 && (int)l.size() > n ? fit(l[i] + " " + l[i + 1], 420, Body) : l[i], t.x + 52, t.y + 12 + i * 22, Body, T.text);
        }
        s_clips.clear();
        unclip();
        voiceFx(v, s_center ? s_box : Rect{0, 0, 0, 0});
        if (!s_tip.empty() && !s_pressed) {
            const float w = wid(s_tip, Small) + 24;
            round(s_tipX, s_tipY - 15, w, 30, 15, T.light ? T.text : T.solid);
            label(s_tip, s_tipX + 12, s_tipY, Small, T.light ? WHITE : T.text);
        }
        if (v.linking) linkModal(v);
        else if (s_page == HomePage) homeModal(v);
        else if (s_phone) phoneModal();
        s_blocked = false;
    }
    if (open < 1) {
        s_clips.clear();
        unclip();
        if (leaving) {}
        else if (fade.w > 0) {
            clip(fade.x, fade.y, fade.w, fade.h);
            const float k = std::max(0.0f, 1 - open * (frame == whole && fade.w < W ? 2.3f : 1.2f));
            crossfade(before, k * k);
            unclip();
        }
    } else if (!before.empty() && !leaving) before = std::vector<uint32_t>();
    window::cursor(s_pressed && s_slide ? window::Hand : s_cursor);
    window::lively(s_anim);
    end();
}


Action touch(const View& v, bool down, bool held, int, int)
{
    Action a;
    window::mouse(s_mx, s_my);
    if (window::takeEnter() && !s_say.text.empty() && !v.busy) {
        a.kind = Action::Say;
        a.text = s_say.text;
        s_say.set("");
        return a;
    }
    const std::string dropped = window::takeDropped();
    if (!dropped.empty()) {
        a.kind = Action::PlayPath;
        a.text = dropped;
        return a;
    }
    auto find = [&](bool right) {
        for (size_t i = s_hits.size(); i-- > 0;)
            if (s_hits[i].right == right && s_hits[i].r.in(s_mx, s_my)) return (int)i;
        return -1;
    };
    if (window::takeRight()) {
        const int i = find(true);
        if (i >= 0) s_hits[i].fn(a);
        return a;
    }
    if (down) {
        const int i = find(false);
        if (i < 0) return a;
        s_press = s_hits[i];
        if (s_press.now) s_press.fn(a);
        else {
            s_pressed = true;
            if (s_press.drag) s_press.drag(s_mx, s_my, false, a);
        }
    } else if (s_pressed && s_press.drag) {
        s_press.drag(s_mx, s_my, !held, a);
        if (!held) s_pressed = false;
    } else if (s_pressed && !held) {
        s_pressed = false;
        const int i = find(false);  // relâché ailleurs : annulé
        if (i >= 0 && s_press.r.in(s_mx, s_my) && s_press.fn) s_press.fn(a);
    }
    if (a.kind == Action::None && s_page == Lists && v.linked && !v.list.loading && !v.list.rows.empty() && !v.choosing) a.kind = Action::Row;  // ouvre la première liste
    return a;
}
} // namespace ui

// ---------------------------------------------------------------- Question avec un champ de texte
std::string window::ask(const std::string& hint, const std::string& initial, const std::string& ok)
{
    using namespace ui;
    Edit e;
    e.set(initial);
    e.anchor = 0;  // tout est sélectionné : taper remplace
    clearKeys();
    std::vector<uint32_t> behind = surface.px;
    const std::vector<uint32_t> first = behind;
    const long long opened = platform::nowMs();
    for (uint32_t& p : behind) p = mix(p, BLACK, 0.55f) | 0xFF000000;
    int answer = 0;
    edit(&e, true);
    s_pressed = false;
    while (!answer && pump()) {
        W = viewW();
        H = viewH();
        s_now = platform::nowMs();
        mouse(s_mx, s_my);
        if (takeEnter()) answer = 1;
        if (keysDown() & KEY_B) answer = 2;
        ui::Action a;
        if (keysDown() & KEY_TOUCH) {
            for (size_t i = s_hits.size(); i-- > 0;)
                if (s_hits[i].r.in(s_mx, s_my)) {
                    s_press = s_hits[i];
                    s_pressed = true;
                    break;
                }
        }
        if (s_pressed && s_press.drag) s_press.drag(s_mx, s_my, false, a);
        if (s_pressed && !(keysHeld() & KEY_TOUCH)) {
            if (s_press.fn && s_press.r.in(s_mx, s_my)) s_press.fn(a);
            s_pressed = false;
        }
        unclip();
        s_hits.clear();
        s_clips.clear();
        s_cursor = Arrow;
        if (behind.size() == surface.px.size()) surface.px = behind;
        else screen(true, T.bg);
        const float w = std::min(480.0f, W - 40);
        const float open = std::min(1.0f, (s_now - opened) / 220.0f), move = (1 - open) * (1 - open);
        const Rect r = {std::floor((W - w) / 2), std::floor(H / 2 - 110 + 26 * move), w, 200};
        shadow(r, 20);
        sheet(r, 20);
        label(fit(hint, w - 56, Title), r.x + 28, r.y + 38, Title, T.text);
        round(r.x + 28, r.y + 68, w - 56, 46, 12, T.accent);
        round(r.x + 29.5f, r.y + 69.5f, w - 59, 43, 11, T.bg);
        field(e, {r.x + 44, r.y + 72, w - 88, 38}, "", true);
        const float bw = (w - 66) / 2;
        button({r.x + 28, r.y + 136, bw, 42}, "Annuler", 0, Normal, [&](ui::Action&) { answer = 2; });
        button({r.x + 38 + bw, r.y + 136, bw, 42}, ok.empty() ? "Valider" : ok, 0, Primary, [&](ui::Action&) { answer = 1; });
        s_clips.clear();
        unclip();
        if (open < 1) crossfade(first, move);
        cursor(s_cursor);
        lively(open < 1);
        present();
    }
    edit(&s_say);
    s_hits.clear();
    s_pressed = false;
    s_press = Hit();
    clearKeys();
    return answer == 1 ? e.text : "";
}
