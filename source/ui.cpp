#include "ui.h"
#include "gfx.h"
#include "qrcodegen.h"
#include <cmath>
#include <deque>
#include <map>
using namespace gfx;

namespace ui {
constexpr int TAB_Y = 194;
enum Ico {
    I_ADD = 0xe145, I_ALARM = 0xe855, I_CHAT = 0xe0b7, I_CHECK = 0xe5ca, I_RIGHT = 0xe5cc, I_LEFT = 0xe5cb, I_CLOSE = 0xe5cd, I_CLOUD = 0xe2bd,
    I_WAVES = 0xe1b8, I_HOME = 0xe88a, I_KEYS = 0xe312, I_MIC = 0xe029, I_NOTE = 0xe405, I_PAUSE = 0xe034, I_PLAY = 0xe037, I_RADIO = 0xe03e,
    I_REFRESH = 0xe5d5, I_MINUS = 0xe15b, I_GEAR = 0xe8b8, I_NEXT = 0xe044, I_PREV = 0xe045, I_SPEAKER = 0xe32d, I_STOP = 0xe047, I_TIMER = 0xe425,
    I_SUN = 0xe430, I_FOLDER = 0xe2c7
};

static struct Theme { Color bg, bg2, card, card2, text, sub, accent, onAccent, soft; } T;
static const Color ACCENTS[] = {rgb(0x2F, 0xC4, 0xEA), rgb(0x8B, 0x7C, 0xFF), rgb(0xFF, 0x7A, 0x9A), rgb(0x45, 0xD0, 0x8A), rgb(0xFF, 0xAE, 0x3D)};
static const Color RED = rgb(0xF0, 0x55, 0x55), GREEN = rgb(0x45, 0xD0, 0x8A), WHITE = rgb(255, 255, 255);

static void theme(const Prefs& p)
{
    Color a = ACCENTS[p.accent % 5];
    if (p.light) T = {rgb(0xF4, 0xF6, 0xFA), rgb(0xE4, 0xEA, 0xF3), WHITE, rgb(0xDD, 0xE4, 0xEE), rgb(0x1A, 0x22, 0x30), rgb(0x5C, 0x68, 0x7C), mix(a, rgb(0, 0, 0), 0.2f), WHITE, 0};
    else T = {rgb(0x10, 0x14, 0x1E), rgb(0x1A, 0x20, 0x30), rgb(0x23, 0x2B, 0x3D), rgb(0x37, 0x42, 0x5A), rgb(0xF2, 0xF5, 0xFA), rgb(0xA4, 0xB0, 0xC4), a, rgb(0x08, 0x18, 0x22), 0};
    T.soft = mix(T.card, T.accent, 0.26f);
}

struct Rect {
    float x, y, w, h;
    bool in(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

static int s_frame = 0, s_lastMsg = -100000;
static Page s_page = Home;
static float s_tabW[4] = {118, 62, 62, 62};

// ---------------------------------------------------------------- Texte
static std::string cut(std::string s)  // retire le dernier caractère UTF-8
{
    while (!s.empty() && (s.back() & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
    return s;
}
static std::string fit(const std::string& in, float w, Font f)
{
    if (width(in, f) <= w) return in;
    static std::map<std::string, std::string> cache;  // clé : texte, largeur et police
    std::string key = in + "\n" + std::to_string((int)w) + "/" + std::to_string(f);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    std::string s = in;
    while (!s.empty() && width(s + "...", f) > w) s = cut(s);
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
        if (width(cand, f) > maxW && !line.empty()) {
            out.push_back(line);
            cand = word;
        }
        while (width(cand, f) > maxW) {
            std::string a = cand;
            while (a.size() > 4 && width(a, f) > maxW) a = cut(a);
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

static std::vector<std::string> wrap(const std::string& s, float maxW, Font f)
{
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
};
static std::deque<Laid> s_log;
static float s_chat = 0, s_height = 0, s_cardScroll = 0, s_cardMax = 0;
static bool s_cardOn = false;

static float bubbleH(const Laid& l) { return l.lines.size() * 18 + (l.who == Bubble::Info ? 4 : 12); }

void add(Bubble::Who who, const std::string& text)
{
    Laid l;
    l.who = who;
    l.lines = wrap(text.size() > 700 ? text.substr(0, text.find(' ', 690)) + " ..." : text, 272, Body);
    if (l.lines.empty()) return;
    for (auto& s : l.lines) l.w = std::fmax(l.w, width(s, Body));
    l.born = s_frame;
    s_log.push_back(l);
    if (s_log.size() > 40) s_log.pop_front();
    s_height = 0;
    for (auto& x : s_log) s_height += bubbleH(x) + 8;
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
void cardShown() { s_cardScroll = 0; }
void setPage(Page p) { s_page = p; }
static int tabOf(Page p) { return p == Devices ? 3 : p; }
void nextTab(int d) { s_page = (Page)((tabOf(s_page) + 4 + d) % 4); }

// ---------------------------------------------------------------- Petits éléments
static void toggle(float x, float y, bool on)
{
    round(x, y, 40, 22, 11, on ? T.accent : T.card2);
    disc(x + (on ? 29 : 11), y + 11, 8, on ? T.onAccent : T.sub);
}
static void alertCard(const AlertRow& a, float x, float y, float w, float h, bool cross)
{
    bool late = a.leftMs <= 0;
    round(x, y, w, h, 14, late ? RED : T.card);
    float p = a.totalMs > 0 ? std::fmin(1, std::fmax(0, (float)a.leftMs / a.totalMs)) : 0;
    float cy = y + h / 2, cx = x + h / 2;
    disc(cx, cy, h / 2 - 7, late ? mix(RED, WHITE, 0.25f) : T.card2);
    arc(cx, cy, h / 2 - 7, 3, p, T.accent);
    icon(a.label == "Alarme" || a.label == "Rappel" ? I_ALARM : I_TIMER, cx, cy, 20, late ? WHITE : T.text);
    text(fit(a.label, w - h - (cross ? 26 : 8), Small), x + h, cy - 19, Small, late ? WHITE : T.sub);
    text(clockText(a.leftMs), x + h, cy - 7, Title, late ? WHITE : T.text);
    if (cross) icon(I_CLOSE, x + w - 16, cy, 20, late ? WHITE : T.sub);
}

// ---------------------------------------------------------------- Écran du haut
static void drawClock(const View& v)
{
    static const char* TIPS[] = {"« Alexa, quel temps fait-il ? »", "« Alexa, mets un minuteur de 5 minutes »", "« Alexa, raconte-moi une blague »", "« Alexa, mets de la musique »", "« Alexa, quelle heure est-il à Tokyo ? »"};
    bool al = !v.alerts.empty();
    text(v.clock, 200, al ? 6 : 26, Clock, T.text, Center);
    text(v.date, 200, al ? 92 : 116, Title, T.sub, Center);
    if (al) {
        size_t n = std::fmin(v.alerts.size(), 3);
        float w = n == 3 ? 124 : 140, x = 200 - (n * (w + 8) - 8) / 2;
        for (size_t i = 0; i < n; i++, x += w + 8) alertCard(v.alerts[i], x, 126, w, 50, false);
    }
    std::string tip = !v.linked ? "Relie ton compte Amazon dans Réglages" : v.prefs.wake ? TIPS[s_frame / 480 % 5] : "Appuie sur le micro pour parler";
    float w = width(tip, Body) + 30;
    round(200 - w / 2, 192, w, 30, 15, T.card);
    text(tip, 200, 198, Body, T.accent, Center);
}

static void topBar(const View& v, const std::string& right)
{
    rect(0, 0, 400, 26, T.bg);
    text(v.clock, 12, 5, Body, T.text);
    std::string r = right;
    if (!v.alerts.empty()) r = v.alerts[0].label + " " + clockText(v.alerts[0].leftMs);
    text(fit(r, 290, Small), 388, 6, Small, T.sub, Right);
}

static void drawChat(const View& v)
{
    float y = s_height < 196 ? 34 : 230 - s_height + s_chat;
    for (auto& l : s_log) {
        float h = bubbleH(l);
        if (y + h > 24 && y < 240) {
            float in = std::fmin(1, (s_frame - l.born) / 10.0f), up = std::floor((1 - in) * (1 - in) * 14);
            float w = l.w + 24, x = l.who == Bubble::Me ? 390 - w : l.who == Bubble::Info ? 200 - w / 2 : 38;
            if (l.who == Bubble::Alexa) {
                disc(22, y + 15 + up, 11, T.accent);
                disc(22, y + 15 + up, 8, T.bg);
            }
            if (l.who != Bubble::Info) round(x, y + up, w, h, 14, l.who == Bubble::Me ? T.accent : T.card);
            for (size_t i = 0; i < l.lines.size(); i++) {
                if (l.who == Bubble::Info) text(l.lines[i], 200, y + 2 + i * 18 + up, Body, T.sub, Center);
                else text(l.lines[i], x + 12, y + 6 + i * 18 + up, Body, l.who == Bubble::Me ? T.onAccent : T.text);
            }
        }
        y += h + 8;
    }
    topBar(v, v.status);
}

static void drawMusicTop(const View& v)
{
    round(20, 48, 150, 150, 16, T.card);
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
        text(l, 186, y, Title, T.text);
        y += 25;
    }
    text(fit(v.artist, 200, Body), 186, y + 2, Body, T.sub);
    round(186, 172, 196, 6, 3, T.card2);
    if (v.lenMs > 0) {
        float p = std::fmin(1, (float)v.posMs / v.lenMs);
        round(186, 172, std::fmax(6, 196 * p), 6, 3, T.accent);
        text(clockText(v.posMs, true), 186, 182, Small, T.sub);
        text(clockText(v.lenMs, true), 382, 182, Small, T.sub, Right);
    } else {
        float x = v.music == 2 ? 78 + 78 * std::sin(s_frame * 0.03f) : 78;
        round(186 + x, 172, 40, 6, 3, T.accent);
        text(v.music == 1 ? "Chargement..." : v.music == 3 ? "En pause" : clockText(v.posMs, true), 186, 182, Small, T.sub);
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
        text(fit(c.title, 370, Title), 18, 32, Title, T.text);
        text(fit(c.sub, 370, Small), 18, 55, Small, T.sub);
        if (v.pic[0]) image(v.pic[0], 60, 108);
        else icon(weatherIcon(c.body), 60, 108, 72, T.accent);
        std::string now = c.now;  // la grande police n'a que les chiffres et le signe degré
        text(now, 108, 84, Big, T.text);
        float x = 124 + width(now, Big);
        auto lines = wrap(c.body, 384 - x, Body);
        for (size_t i = 0; i < lines.size() && i < 2; i++) text(lines[i], x, 80 + i * 18, Body, T.text);
        if (!c.high.empty()) text("Max " + c.high + "   Min " + c.low, x, 80 + std::fmin(lines.size(), 2) * 18 + 2, Small, T.sub);
        size_t n = c.days.size();
        float w = n ? (372 - (n - 1) * 6) / n : 0;
        for (size_t i = 0; i < n; i++) {
            float dx = 14 + i * (w + 6);
            round(dx, 146, w, 84, 14, T.card);
            text(fit(c.days[i].name, w - 6, Small), dx + w / 2, 151, Small, T.sub, Center);
            if (v.pic[1 + i]) image(v.pic[1 + i], dx + w / 2, 184);
            else icon(I_CLOUD, dx + w / 2, 184, 36, T.accent);
            text(c.days[i].high + "  " + c.days[i].low, dx + w / 2, 208, Small, T.text, Center);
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
        text(l, left, y, Title, T.text);
        y += 25;
    }
    if (!c.sub.empty()) {
        text(fit(c.sub, w, Small), left, y, Small, T.accent);
        y += 18;
    }
    y += 4;
    if (c.kind == Card::List) {
        for (auto& r : c.rows) {
            auto lines = wrap(r.second.empty() ? r.first : r.second, w - 60, Body);
            float h = std::fmax(1, lines.size()) * 18 + 10;
            if (y + h > 20 && y < 240) {
                round(left - 6, y, w + 12, h, 12, T.card);
                if (!r.second.empty()) text(fit(r.first, 44, Body), left + 6, y + 5, Body, T.accent);
                for (size_t i = 0; i < lines.size(); i++) text(lines[i], left + (r.second.empty() ? 8 : 52), y + 5 + i * 18, Body, T.text);
            }
            y += h + 6;
        }
    } else
        for (auto& l : wrap(c.body, w, Body)) {
            if (y > 10 && y < 240) text(l, left, y, Body, T.text);
            y += 19;
        }
    s_cardMax = std::fmax(0, y - y0 - 196);
    if (s_cardMax > 0) {
        float h = 190 * 196 / (196 + s_cardMax);
        round(392, 36 + (190 - h) * s_cardScroll / s_cardMax, 4, h, 2, T.card2);
    }
    topBar(v, "B : fermer");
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
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(6)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
    static std::string made;
    static int n = 0;
    if (made != v.link) {
        made = v.link;
        n = qrcodegen_encodeText(made.c_str(), tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true) ? qrcodegen_getSize(qr) : 0;
    }
    round(14, 19, 202, 202, 18, WHITE);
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
    text("Scanne-moi !", 310, 40, Title, T.text, Center);
    text("avec l'appareil photo", 310, 74, Body, T.sub, Center);
    text("de ton téléphone,", 310, 92, Body, T.sub, Center);
    text("sur le même Wi-Fi.", 310, 110, Body, T.sub, Center);
    text("Ou tape :", 310, 148, Small, T.sub, Center);
    size_t s = v.link.find("//");
    std::string l = v.link.substr(s == std::string::npos ? 0 : s + 2);
    float w = width(l, Body) + 24;
    round(310 - w / 2, 166, w, 28, 14, T.card);
    text(l, 310, 171, Body, T.accent, Center);
}

static void drawTop(const View& v)
{
    screen(true, T.bg);
    grad(0, 0, 400, 240, T.bg, T.bg2);
    bool active = v.busy || v.recording || v.speaking;
    s_cardOn = v.card && !v.linking;
    if (v.linking) drawQr(v);
    else if (v.card) drawCard(v);
    else if (!s_log.empty() && (s_frame - s_lastMsg < 60 * (v.music ? 8 : 40) || (active && s_frame - s_lastMsg < 60 * 60))) drawChat(v);
    else if (v.music) drawMusicTop(v);
    else drawClock(v);
    drawGlow(v);
}

// ---------------------------------------------------------------- Écran du bas : toucher
static float s_scroll[5] = {0, 0, 0, 0, 0};
static bool s_down = false, s_drag = false, s_long = false;
static int s_x0, s_y0, s_px, s_py, s_t0;
static bool s_filesTab = false, s_chronoTab = false;
static int s_timer = 300;  // durée réglée, en secondes
static const int PRESETS[] = {60, 180, 300, 600, 900, 1800, 3600};
static const char* PRESET_NAMES[] = {"1 min", "3 min", "5 min", "10 min", "15 min", "30 min", "1 h"};

static const Rect R_MIC = {116, 12, 88, 88}, R_WRITE = {28, 26, 60, 60}, R_WAKE = {232, 26, 60, 60}, R_DEV = {92, 100, 136, 22}, R_CLOSE = {90, 178, 140, 38};
static const Rect R_PLAY = {210, 12, 48, 48}, R_NEXT = {262, 12, 46, 48}, R_SEG = {70, 70, 180, 26};
static const Rect R_TSEG = {60, 6, 200, 28}, R_MINUS = {14, 42, 44, 44}, R_PLUS = {176, 42, 44, 44}, R_START = {232, 44, 78, 40}, R_CGO = {70, 120, 84, 42}, R_CZERO = {166, 120, 84, 42};

static bool pressed(const Rect& r) { return s_down && !s_drag && r.in(s_x0, s_y0); }

static std::vector<Rect> chips(const View& v)
{
    std::vector<Rect> c;
    float x[2] = {12, 12};
    for (auto& q : v.quick) {
        int row = x[1] < x[0] ? 1 : 0;
        float w = std::fmin(width(q, Body) + 26, 220);
        c.push_back({x[row] - s_scroll[Home], 124.0f + row * 34, w, 29});
        x[row] += w + 8;
    }
    return c;
}
static Rect preset(int i) { return {12.0f + i * 66 - s_scroll[Timers], 94, 60, 28}; }
static Rect alertRect(int i) { return {12.0f + (i % 2) * 152, 128.0f + (i / 2) * 60, 144, 54}; }

struct Row {
    std::string label, value;
    Action::Kind kind;
    enum Look { Toggle, Value, Slider, Dots, Button } look;
    int on;
};
static std::vector<Row> rows(const View& v)
{
    static const char* SENS[] = {"Faible", "Normale", "Forte"};
    const Prefs& p = v.prefs;
    std::vector<Row> r = {
        {"Appareil", v.devices.empty() ? "Aucun" : v.devices[v.sel].name, Action::Refresh, Row::Value, 0},
        {"Mot magique « Alexa »", "", Action::ToggleWake, Row::Toggle, p.wake},
        {"Sensibilité du mot magique", SENS[p.sens], Action::Sens, Row::Value, 0},
        {"Continuer la conversation", "", Action::Follow, Row::Toggle, p.follow},
        {"Volume", "", Action::Volume, Row::Slider, p.volume},
        {"Petits sons", "", Action::Sounds, Row::Toggle, p.sounds},
        {"Thème clair", "", Action::Theme, Row::Toggle, p.light},
        {"Couleur", "", Action::Accent, Row::Dots, p.accent},
        {"Éteindre l'écran au repos", "", Action::Dim, Row::Toggle, p.dim},
        {v.linked ? "Compte et clé vocale" : "Relier mon compte Amazon", "QR code", Action::Link, Row::Value, 0},
    };
    if (v.linked) r.push_back({v.confirmUnlink ? "Appuie encore pour confirmer" : "Déconnecter ce compte", "", Action::Unlink, Row::Button, 0});
    return r;
}

static float listY() { return s_page == Music ? 102 : 42; }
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
    case Music: return std::fmax(0, (s_filesTab ? v.files : v.radios).size() * rowH() + 4 - view);
    case Timers: return s_chronoTab ? 0 : 7 * 66 + 18 - 320;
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
        for (int i = 0; i < 4; i++) {
            if (x >= e && x < e + s_tabW[i]) setPage((Page)i);
            e += s_tabW[i];
        }
        return a;
    }
    switch (s_page) {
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
        if (R_PLAY.in(x, y)) set(Action::PlayPause);
        else if (R_NEXT.in(x, y)) set(v.canSkip ? Action::Next : Action::StopSound, 1);
        else if (R_SEG.in(x, y)) {
            s_filesTab = x >= R_SEG.x + R_SEG.w / 2;
            s_scroll[Music] = 0;
        } else if (y >= listY()) {
            int i = (int)((y - listY() + s_scroll[Music]) / rowH());
            if (i < (int)(s_filesTab ? v.files : v.radios).size()) set(s_filesTab ? Action::PlayFile : Action::PlayRadio, i);
        }
        break;
    }
    case Timers:
        if (R_TSEG.in(x, y)) s_chronoTab = x >= 160;
        else if (s_chronoTab) {
            if (R_CGO.in(x, y)) set(Action::ChronoToggle);
            if (R_CZERO.in(x, y)) set(Action::ChronoReset);
        } else {
            int step = s_timer < 300 ? 30 : s_timer < 1800 ? 60 : 300;
            if (R_MINUS.in(x, y)) s_timer = std::fmax(30, s_timer - (s_timer <= 300 ? 30 : s_timer <= 1800 ? 60 : 300));
            if (R_PLUS.in(x, y)) s_timer = std::fmin(24 * 3600, s_timer + step);
            if (R_START.in(x, y)) set(Action::TimerStart, s_timer);
            for (int i = 0; i < 7; i++)
                if (preset(i).in(x, y)) set(Action::TimerStart, PRESETS[i]);
            for (int i = 0; i < (int)v.alerts.size() && i < 2; i++)
                if (alertRect(i).in(x, y)) set(Action::TimerCancel, i);
        }
        break;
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
            set(r[i].kind);
        break;
    }
    }
    return a;
}

Action touch(const View& v, bool down, bool held, int x, int y)
{
    Action a;
    if (down) {
        s_down = true;
        s_drag = s_long = false;
        s_x0 = s_px = x;
        s_y0 = s_py = y;
        s_t0 = s_frame;
        if (!v.linking && s_page == Home && R_MIC.in(x, y)) {
            a.kind = v.speaking || v.ringing ? Action::StopSound : Action::MicDown;
            s_down = false;
        }
        return a;
    }
    if (!s_down) return a;
    if (held) {
        if (std::abs(x - s_x0) + std::abs(y - s_y0) > 9) s_drag = true;
        if (s_drag && !v.linking && s_y0 < TAB_Y) {
            float& s = s_scroll[s_page];
            s = std::fmin(maxScroll(v), std::fmax(0, s + (s_page == Home || s_page == Timers ? s_px - x : s_py - y)));
        }
        s_px = x;
        s_py = y;
        int t = s_frame - s_t0;
        if (!s_drag && !v.linking && s_page == Home && !s_long && t > 40) {
            s_long = true;
            a = tap(v, s_x0, s_y0, true);
            if (a.kind != Action::EditQuick) a = Action();
            else s_down = false;
        }
        if (!s_drag && s_page == Timers && t > 25 && t % 5 == 0 && (R_MINUS.in(x, y) || R_PLUS.in(x, y))) {  // appui maintenu : défile vite
            tap(v, x, y, false);
            s_long = true;
        }
        return a;
    }
    s_down = false;
    if (s_drag || (s_long && s_page == Timers)) return a;
    if (v.linking) {
        if (R_CLOSE.in(s_x0, s_y0)) a.kind = Action::CloseLink;
        return a;
    }
    return tap(v, s_x0, s_y0, false);
}

// ---------------------------------------------------------------- Écran du bas : dessin
static void segment(const Rect& r, const char* a, const char* b, bool second)
{
    round(r.x, r.y, r.w, r.h, r.h / 2, T.card);
    round(r.x + (second ? r.w / 2 : 0) + 2, r.y + 2, r.w / 2 - 4, r.h - 4, r.h / 2 - 2, T.accent);
    text(a, r.x + r.w / 4, r.y + r.h / 2 - 8, Small, second ? T.sub : T.onAccent, Center);
    text(b, r.x + r.w * 3 / 4, r.y + r.h / 2 - 8, Small, second ? T.onAccent : T.sub, Center);
}

static void drawHome(const View& v)
{
    const float cx = 160, cy = 56;
    bool stop = v.speaking || v.ringing;
    Color c = v.recording ? RED : !v.linked ? T.card2 : T.accent;
    if (v.recording || v.speaking) {
        float k = v.recording ? std::fmin(1, v.level * 2.5f) : 0.5f + 0.5f * std::sin(s_frame * 0.12f);
        glow(cx, cy, 42 + 11 * k, alpha(c, 50));
        glow(cx, cy, 40 + 6 * k, alpha(c, 80));
    } else
        disc(cx, cy, 42, mix(T.bg, c, 0.2f));
    disc(cx, cy, 36, c);
    Color ink = v.recording ? WHITE : v.linked ? T.onAccent : T.sub;
    if (v.busy && v.linked && !stop)
        for (int i = 0; i < 3; i++) disc(cx - 13 + i * 13, cy - std::floor(5 * std::fmax(0, std::sin(s_frame * 0.14f - i * 0.8f))), 4, ink);
    else icon(stop ? I_STOP : I_MIC, cx, cy, 36, ink);

    disc(58, 56, 25, pressed(R_WRITE) ? T.card2 : T.card);
    icon(I_KEYS, 58, 56, 20, T.text);
    disc(262, 56, 25, v.prefs.wake ? T.accent : T.card);
    icon(I_WAVES, 262, 56, 20, v.prefs.wake ? T.onAccent : T.sub);
    text("Écrire", 58, 84, Small, T.sub, Center);
    text(v.prefs.wake ? "Mot magique" : "Désactivé", 262, 84, Small, T.sub, Center);
    std::string h = v.recording ? "Je t'écoute..." : stop ? "Appuie pour arrêter" : v.busy ? v.status : !v.linked ? "Compte non relié" : v.devices.empty() ? "" : v.devices[v.sel].name;
    h = fit(h, 150, Small);
    float w = width(h, Small);
    text(h, 160, 102, Small, T.sub, Center);
    if (!v.recording && !stop && !v.busy && v.linked) icon(I_RIGHT, 160 + w / 2 + 9, 110, 20, T.sub);

    auto cs = chips(v);
    for (size_t i = 0; i < cs.size(); i++) {
        const Rect& r = cs[i];
        if (r.x > 320 || r.x + r.w < 0) continue;
        bool p = pressed(r);
        round(r.x, r.y, r.w, r.h, 14, p ? T.accent : T.card);
        text(fit(v.quick[i], r.w - 20, Body), r.x + r.w / 2, r.y + 5, Body, p ? T.onAccent : T.text, Center);
    }
}

static void drawMusic(const View& v)
{
    const auto& list = s_filesTab ? v.files : v.radios;
    int on = s_filesTab ? v.playingFile : v.playing;
    for (size_t i = 0; i < list.size(); i++) {
        float y = listY() + i * rowH() - s_scroll[Music];
        if (y < 60 || y > TAB_Y) continue;
        Rect r = {10, y, 300, rowH() - 5};
        bool me = (int)i == on && v.music;
        round(r.x, r.y, r.w, r.h, 12, me ? T.soft : pressed(r) ? T.card2 : T.card);
        icon(me ? I_WAVES : s_filesTab ? I_NOTE : I_RADIO, 30, y + 16, 20, me ? T.accent : T.sub);
        text(fit(list[i], 250, Body), 48, y + 7, Body, T.text);
    }
    if (list.empty()) {
        text(s_filesTab ? "Mets tes MP3 dans le dossier" : "Aucune radio", 160, 120, Body, T.sub, Center);
        if (s_filesTab) text("« music » de la carte SD.", 160, 138, Body, T.sub, Center);
    }
    rect(0, 0, 320, 100, T.bg);
    round(8, 6, 304, 60, 18, T.card);
    if (v.pic[7]) image(v.pic[7], 38, 36);
    else {
        round(16, 14, 44, 44, 10, T.card2);
        icon(I_NOTE, 38, 36, 20, v.music ? T.accent : T.sub);
    }
    text(fit(v.music ? v.song : "Rien en lecture", 134, Body), 70, 16, Body, T.text);
    text(fit(v.music == 1 ? "Chargement..." : v.music ? v.artist : "Choisis une radio", 134, Small), 70, 36, Small, T.sub);
    disc(234, 36, 20, v.music ? T.accent : T.card2);
    icon(v.music == 1 || v.music == 2 ? I_PAUSE : I_PLAY, 234, 36, 20, v.music ? T.onAccent : T.sub);
    if (pressed(R_NEXT)) disc(285, 36, 18, T.card2);
    icon(v.canSkip ? I_NEXT : I_STOP, 285, 36, 20, v.music ? T.text : T.sub);
    segment(R_SEG, "Radios", "Carte SD", s_filesTab);
}

static void drawTimers(const View& v)
{
    segment(R_TSEG, "Minuteur", "Chronomètre", s_chronoTab);
    if (s_chronoTab) {
        char c[8];
        snprintf(c, sizeof(c), ".%lld", v.chronoMs / 100 % 10);
        text(clockText(v.chronoMs, true) + c, 160, 58, Big, T.text, Center);
        round(R_CGO.x, R_CGO.y, R_CGO.w, R_CGO.h, 21, v.chronoOn ? T.card2 : T.accent);
        icon(v.chronoOn ? I_PAUSE : I_PLAY, R_CGO.x + 42, R_CGO.y + 21, 20, v.chronoOn ? T.text : T.onAccent);
        round(R_CZERO.x, R_CZERO.y, R_CZERO.w, R_CZERO.h, 21, pressed(R_CZERO) ? T.card2 : T.card);
        text("Zéro", R_CZERO.x + 42, R_CZERO.y + 12, Body, T.text, Center);
        return;
    }
    disc(36, 64, 20, pressed(R_MINUS) ? T.card2 : T.card);
    icon(I_MINUS, 36, 64, 20, T.text);
    disc(198, 64, 20, pressed(R_PLUS) ? T.card2 : T.card);
    icon(I_ADD, 198, 64, 20, T.text);
    text(clockText(s_timer * 1000LL), 117, 42, s_timer >= 3600 ? Title : Big, T.text, Center);
    round(R_START.x, R_START.y, R_START.w, R_START.h, 20, pressed(R_START) ? mix(T.accent, T.text, 0.3f) : T.accent);
    text("Lancer", R_START.x + R_START.w / 2, R_START.y + 11, Body, T.onAccent, Center);
    for (int i = 0; i < 7; i++) {
        Rect r = preset(i);
        bool p = pressed(r);
        round(r.x, r.y, r.w, r.h, 14, p ? T.accent : T.card);
        text(PRESET_NAMES[i], r.x + r.w / 2, r.y + 6, Small, p ? T.onAccent : T.text, Center);
    }
    for (int i = 0; i < (int)v.alerts.size() && i < 2; i++) {
        Rect r = alertRect(i);
        alertCard(v.alerts[i], r.x, r.y, r.w, r.h, true);
    }
    if (v.alerts.empty()) text("Ou dis « Alexa, minuteur 10 minutes »", 160, 146, Body, T.sub, Center);
}

static void drawDevices(const View& v)
{
    for (size_t i = 0; i < v.devices.size(); i++) {
        float y = listY() + i * rowH() - s_scroll[Devices];
        if (y < -40 || y > TAB_Y) continue;
        bool on = (int)i == v.sel;
        Rect r = {10, y, 300, rowH() - 5};
        round(r.x, r.y, r.w, r.h, 13, on ? T.soft : pressed(r) ? T.card2 : T.card);
        disc(32, y + 20, 14, on ? T.accent : T.card2);
        icon(I_SPEAKER, 32, y + 20, 20, on ? T.onAccent : T.text);
        text(fit(v.devices[i].name, 205, Body), 54, y + 3, Body, T.text);
        disc(58, y + 28, 3, v.devices[i].online ? GREEN : RED);
        text(fit(v.devices[i].sub, 210, Small), 67, y + 20, Small, T.sub);
        if (on) icon(I_CHECK, 290, y + 20, 20, T.accent);
    }
    rect(0, 0, 320, 40, T.bg);
    icon(I_LEFT, 22, 21, 20, T.text);
    text("Appareils", 40, 9, Title, T.text);
    round(208, 8, 104, 27, 13, T.card);
    icon(I_REFRESH, 224, 21, 20, T.accent);
    text("Actualiser", 270, 14, Small, T.text, Center);
    if (v.devices.empty()) text("Relie d'abord ton compte.", 160, 100, Body, T.sub, Center);
}

static void drawSettings(const View& v)
{
    float y = listY() - s_scroll[SettingsPage];
    for (auto& x : rows(v)) {
        if (y > -40 && y < TAB_Y) {
            Rect rr = {10, y, 300, rowH() - 5};
            round(rr.x, rr.y, rr.w, rr.h, 13, pressed(rr) && x.look != Row::Slider ? T.card2 : T.card);
            text(x.label, 24, y + 11, Body, x.look == Row::Button ? RED : T.text);
            float cy = y + 19;
            switch (x.look) {
            case Row::Toggle: toggle(260, cy - 11, x.on); break;
            case Row::Value:
                text(fit(x.value, 150, Body), 284, y + 11, Body, T.accent, Right);
                icon(I_RIGHT, 296, cy + 1, 20, T.sub);
                break;
            case Row::Slider: {
                float k = std::floor(140 * x.on / 100.0f);
                round(150, cy - 3, 140, 6, 3, T.card2);
                if (k > 6) round(150, cy - 3, k, 6, 3, T.accent);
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
    if (y < TAB_Y) text("Alexa 3DS non officiel - " + v.build, 160, y + 2, Small, T.sub, Center);
    rect(0, 0, 320, 40, T.bg);
    text("Réglages", 16, 9, Title, T.text);
}

static void drawBottom(const View& v)
{
    screen(false, T.bg);
    if (v.linking) {
        text("Relier ton compte", 160, 14, Title, T.text, Center);
        static const char* S[] = {"Scanne le QR code du haut.", "Connecte-toi sur le site d'Amazon.", "Colle l'adresse de la page d'arrivée."};
        for (int i = 0; i < 3; i++) {
            float y = 52 + i * 40;
            round(14, y, 292, 34, 15, T.card);
            disc(34, y + 17, 11, T.accent);
            text(std::to_string(i + 1), 34, y + 8, Body, T.onAccent, Center);
            text(S[i], 54, y + 8, Body, T.text);
        }
        round(R_CLOSE.x, R_CLOSE.y, R_CLOSE.w, R_CLOSE.h, 19, pressed(R_CLOSE) ? T.accent : T.card2);
        text("Fermer", 160, R_CLOSE.y + 10, Body, T.text, Center);
        return;
    }
    switch (s_page) {
    case Home: drawHome(v); break;
    case Music: drawMusic(v); break;
    case Timers: drawTimers(v); break;
    case SettingsPage: drawSettings(v); break;
    case Devices: drawDevices(v); break;
    }
    // Onglets : l'onglet choisi s'élargit et montre son nom.
    rect(0, TAB_Y - 1, 320, 47, T.bg);
    round(8, TAB_Y + 2, 304, 40, 20, T.card);
    static const char* N[] = {"Accueil", "Musique", "Minuteurs", "Réglages"};
    static const int IC[] = {I_HOME, I_NOTE, I_TIMER, I_GEAR};
    float x = 8;
    for (int i = 0; i < 4; i++) {
        bool on = i == tabOf(s_page);
        s_tabW[i] += ((on ? 118 : 62) - s_tabW[i]) * 0.3f;
        if (std::fabs((on ? 118 : 62) - s_tabW[i]) < 0.6f) s_tabW[i] = on ? 118 : 62;
        float w = s_tabW[i], cy = TAB_Y + 22;
        if (w > 64) round(x + 4, TAB_Y + 6, w - 8, 32, 16, alpha(T.soft, (int)std::fmin(255, (w - 62) * 4.6f)));
        if (on && w > 108) {
            float tw = width(N[i], Small) + 24, l = x + (w - tw) / 2;
            icon(IC[i], l + 9, cy, 20, T.accent);
            text(N[i], l + 24, cy - 8, Small, T.text);
        } else
            icon(IC[i], x + w / 2, cy, 20, on ? T.accent : T.sub);
        if ((i == 1 && v.music == 2 && !on) || (i == 2 && !v.alerts.empty() && !on)) disc(x + w / 2 + 11, cy - 9, 3, T.accent);
        x += w;
    }
}

void draw(const View& v)
{
    s_frame++;
    theme(v.prefs);
    s_scroll[s_page] = std::fmin(s_scroll[s_page], maxScroll(v));
    begin();
    drawTop(v);
    drawBottom(v);
    end();
}
} // namespace ui
