// Dessin de la version PC : mêmes fonctions que gfx_3ds.cpp, calculées à la taille exacte de la fenêtre (rien n'est agrandi).
#include "gfx.h"
#include "card.h"
#include "gfx_pc.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <tuple>
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

extern const unsigned char FONT_BOLD[], FONT_SEMI[], FONT_ICONS[];

namespace gfx {
Surface surface;  // toute la fenêtre
static Surface* const s = &surface;
static float S = 1;
static int cx0, cy0, cx1, cy1;  // zone où l'on a le droit de dessiner, en pixels
static stbtt_fontinfo s_bold, s_semi, s_icons;
// Small, Body, Title, Big, Clock : tailles pour un écran d'ordinateur
static const float EM[] = {12.5f, 15, 20, 30, 56};
static const float BASE[] = {13, 16, 21, 31, 58};

struct Glyph { int w = 0, h = 0, ox = 0, oy = 0; std::vector<uint8_t> a; };
static std::map<uint64_t, Glyph> s_glyphs;
static std::map<uint64_t, float> s_advance;
static std::map<int, std::shared_ptr<Picture>> s_images;
static std::map<std::tuple<int, int, int, bool>, std::vector<uint32_t>> s_fitted;
static int s_next = 1;

void resize(int w, int h, float k)
{
    if (k != S) s_glyphs.clear();
    S = k;
    if (w != surface.w || h != surface.h) {
        surface.w = w;
        surface.h = h;
        surface.px.assign((size_t)w * h, 0xFF000000);
    }
    unclip();
}
float scale() { return S; }
float viewW() { return surface.w / S; }
float viewH() { return surface.h / S; }
static int px(float v);
void clip(float x, float y, float w, float h)
{
    cx0 = std::max(0, px(x)); cy0 = std::max(0, px(y)); cx1 = std::min(surface.w, px(x + w)); cy1 = std::min(surface.h, px(y + h));
}
void unclip() { cx0 = cy0 = 0; cx1 = surface.w; cy1 = surface.h; }

void init()
{
    stbtt_InitFont(&s_bold, FONT_BOLD, 0);
    stbtt_InitFont(&s_semi, FONT_SEMI, 0);
    stbtt_InitFont(&s_icons, FONT_ICONS, 0);
    windowInit();
}
void shutdown() { windowExit(); }
void begin() {}
void end() { windowPresent(); }

Color mix(Color a, Color b, float t)
{
    Color o = 0;
    for (int k = 0; k < 32; k += 8) {
        float x = a >> k & 255, y = b >> k & 255;
        o |= (Color)(x + (y - x) * t + 0.5f) << k;
    }
    return o;
}

static inline void blend(uint32_t& d, Color c, unsigned a)  // a : 0 à 255
{
    if (a >= 255) {
        d = c | 0xFF000000;
        return;
    }
    if (!a) return;
    const uint32_t rb = d & 0xFF00FF, g = d & 0xFF00, crb = c & 0xFF00FF, cg = c & 0xFF00;
    a += a >> 7;
    d = 0xFF000000 | (((rb * (256 - a) + crb * a) >> 8) & 0xFF00FF) | (((g * (256 - a) + cg * a) >> 8) & 0xFF00);
}
static int px(float v) { return (int)std::floor(v * S + 0.5f); }

void screen(bool, Color c)
{
    unclip();
    std::fill(s->px.begin(), s->px.end(), c | 0xFF000000);
}
static void fill(int x0, int y0, int x1, int y1, Color c)
{
    x0 = std::max(x0, cx0); y0 = std::max(y0, cy0); x1 = std::min(x1, cx1); y1 = std::min(y1, cy1);
    const unsigned a = c >> 24;
    for (int y = y0; y < y1; y++) {
        uint32_t* l = &s->px[(size_t)y * s->w];
        if (a == 255) std::fill(l + x0, l + std::max(x0, x1), c);
        else for (int x = x0; x < x1; x++) blend(l[x], c, a);
    }
}
void rect(float x, float y, float w, float h, Color c) { fill(px(x), px(y), px(x + w), px(y + h), c); }
void grad(float x, float y, float w, float h, Color a, Color b)
{
    const int y0 = px(y), y1 = px(y + h);
    for (int j = std::max(cy0, y0); j < std::min(y1, cy1); j++) fill(px(x), j, px(x + w), j + 1, mix(a, b, y1 > y0 ? (j - y0 + 0.5f) / (y1 - y0) : 0));
}

static void rounded(float x0, float y0, float x1, float y1, float r, Color c)  // en pixels réels
{
    const unsigned ca = c >> 24;
    const int top = std::max(cy0, (int)std::floor(y0)), bottom = std::min(cy1, (int)std::ceil(y1));
    for (int y = top; y < bottom; y++) {
        const float cy = y + 0.5f, dy = std::max(std::max(y0 + r - cy, cy - y1 + r), 0.0f);
        uint32_t* l = &s->px[(size_t)y * s->w];
        const int a = std::max(cx0, (int)std::floor(x0)), b = std::max(a, std::min(cx1, (int)std::ceil(x1)));
        const int ia = std::min(b, std::max(a, (int)std::ceil(x0 + r))), ib = std::max(ia, std::min(b, (int)std::floor(x1 - r)));
        auto edge = [&](int from, int to) {
            for (int x = from; x < to; x++) {
                const float cx = x + 0.5f, dx = std::max(std::max(x0 + r - cx, cx - x1 + r), 0.0f);
                float k = r > 0 ? r - std::sqrt(dx * dx + dy * dy) + 0.5f : 1;
                k = std::min(k, 1.0f) * std::min(1.0f, std::min(std::min(cx - x0, x1 - cx), std::min(cy - y0, y1 - cy)) + 0.5f);
                if (k > 0) blend(l[x], c, (unsigned)(ca * k + 0.5f));
            }
        };
        edge(a, ia);
        const float mid = std::min(1.0f, std::max(0.0f, r - dy + 0.5f)) * std::min(1.0f, std::min(cy - y0, y1 - cy) + 0.5f);
        const unsigned ma = r > 0 ? (unsigned)(ca * std::max(0.0f, mid) + 0.5f) : ca;
        if (ma == 255) std::fill(l + ia, l + ib, c);
        else for (int x = ia; x < ib; x++) blend(l[x], c, ma);
        edge(ib, b);
    }
}
void round(float x, float y, float w, float h, float r, Color c)
{
    const float x0 = px(x), y0 = px(y), x1 = px(x + w), y1 = px(y + h);
    if (x1 > x0 && y1 > y0) rounded(x0, y0, x1, y1, std::min(r * S, std::min(x1 - x0, y1 - y0) / 2), c);
}
// Calculé une fois par taille et par couleur, puis recopié. Un léger grain évite les bandes visibles.
void aurora(Color base, Color a, Color b)
{
    static std::vector<uint32_t> made;
    static Color was[3];
    if (made.size() != s->px.size() || was[0] != base || was[1] != a || was[2] != b) {
        was[0] = base; was[1] = a; was[2] = b;
        made.resize(s->px.size());
        const float R = std::max(s->w, s->h);
        auto blob = [&](float x, float y, float cx, float cy, float rx, float ry) {
            const float dx = (x - cx * s->w) / (rx * R), dy = (y - cy * s->h) / (ry * R);
            return std::exp(-(dx * dx + dy * dy));
        };
        const int G = 16, gw = s->w / G + 2, gh = s->h / G + 2;  // calcul sur une grille, puis lissage
        std::vector<float> m(gw * gh * 2);
        for (int j = 0; j < gh; j++)
            for (int i = 0; i < gw; i++) {
                const float x = i * G, y = j * G;
                m[(j * gw + i) * 2] = std::min(1.0f, 0.95f * blob(x, y, 0.40f, 0.10f, 0.27f, 0.24f) + 0.35f * blob(x, y, 0.18f, -0.05f, 0.2f, 0.12f));
                m[(j * gw + i) * 2 + 1] = std::min(1.0f, blob(x, y, 0.62f, 0.38f, 0.24f, 0.26f) + 0.3f * blob(x, y, 0.95f, 0.9f, 0.3f, 0.2f));
            }
        unsigned seed = 1;
        for (int y = 0; y < s->h; y++)
            for (int x = 0; x < s->w; x++) {
                const int i = x / G, j = y / G;
                const float u = (float)(x % G) / G, v = (float)(y % G) / G;
                auto at = [&](int k) {
                    const float *p = &m[(j * gw + i) * 2 + k], *q = p + gw * 2;
                    return (p[0] * (1 - u) + p[2] * u) * (1 - v) + (q[0] * (1 - u) + q[2] * u) * v;
                };
                const float ka = at(0), kb = at(1);
                seed = seed * 1664525 + 1013904223;
                const float grain = (seed >> 24) / 255.0f;
                uint32_t o = 0xFF000000;
                for (int c = 0; c < 24; c += 8) {
                    float t = base >> c & 255;
                    t += ((float)(a >> c & 255) - t) * ka;
                    t += ((float)(b >> c & 255) - t) * kb;
                    o |= (uint32_t)std::min(255.0f, std::max(0.0f, t + grain)) << c;
                }
                made[(size_t)y * s->w + x] = o;
            }
    }
    s->px = made;
}
void roundGrad(float x, float y, float w, float h, float r, Color a, Color b)
{
    const int t = cy0, u = cy1, y0 = px(y), y1 = px(y + h);
    for (int j = std::max(t, y0); j < std::min(u, y1); j++) {
        cy0 = j;
        cy1 = j + 1;
        round(x, y, w, h, r, mix(a, b, (j - y0 + 0.5f) / (y1 - y0)));
    }
    cy0 = t;
    cy1 = u;
}
void disc(float cx, float cy, float r, Color c) { rounded((cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S, r * S, c); }
void glow(float cx, float cy, float r, Color c) { disc(cx, cy, r, c); }
void arc(float cx, float cy, float r, float thick, float part, Color c)
{
    const float X = cx * S, Y = cy * S, R = r * S, I = (r - thick) * S;
    for (int y = std::max(cy0, (int)(Y - R)); y < std::min(cy1, (int)(Y + R) + 1); y++)
        for (int x = std::max(cx0, (int)(X - R)); x < std::min(cx1, (int)(X + R) + 1); x++) {
            const float dx = x + 0.5f - X, dy = y + 0.5f - Y, d = std::sqrt(dx * dx + dy * dy), k = std::min(1.0f, std::min(R - d, d - I) + 0.5f);
            if (k <= 0) continue;
            float a = std::atan2(dx, -dy) / 6.2831853f;
            if (a < 0) a += 1;
            if (a <= part) blend(s->px[(size_t)y * s->w + x], c, (unsigned)((c >> 24) * k));
        }
}

static unsigned next(const std::string& t, size_t& i)
{
    unsigned u = (uint8_t)t[i++];
    int n = u >= 0xF0 ? 3 : u >= 0xE0 ? 2 : u >= 0xC0 ? 1 : 0;
    if (n) {
        u &= 0x3F >> n;
        while (n-- && i < t.size()) u = u << 6 | (t[i++] & 63);
    }
    return u;
}
static const Glyph& glyph(const stbtt_fontinfo& f, int id, float em, unsigned u)
{
    const uint64_t key = (uint64_t)id << 32 | u;
    auto it = s_glyphs.find(key);
    if (it != s_glyphs.end()) return it->second;
    Glyph& g = s_glyphs[key];
    const float k = stbtt_ScaleForMappingEmToPixels(&f, em * S);
    if (uint8_t* b = stbtt_GetCodepointBitmap(&f, k, k, u, &g.w, &g.h, &g.ox, &g.oy)) {
        g.a.assign(b, b + (size_t)g.w * g.h);
        stbtt_FreeBitmap(b, nullptr);
    }
    return g;
}
static void stamp(const Glyph& g, int x, int y, Color c)
{
    const unsigned ca = c >> 24;
    for (int j = std::max(0, cy0 - y); j < g.h && y + j < cy1; j++) {
        uint32_t* l = &s->px[(size_t)(y + j) * s->w];
        for (int i = std::max(0, cx0 - x); i < g.w && x + i < cx1; i++)
            if (unsigned a = g.a[(size_t)j * g.w + i]) blend(l[x + i], c, a * ca / 255);
    }
}
static const stbtt_fontinfo& face(Font f) { return f == Body ? s_semi : s_bold; }
static float advance(Font f, unsigned u)  // identique à la 3DS, quelle que soit la taille de la fenêtre
{
    const uint64_t key = (uint64_t)f << 32 | u;
    auto it = s_advance.find(key);
    if (it != s_advance.end()) return it->second;
    int a, b;
    stbtt_GetCodepointHMetrics(&face(f), u, &a, &b);
    return s_advance[key] = a * stbtt_ScaleForMappingEmToPixels(&face(f), EM[f]);
}
float width(const std::string& t, Font f)
{
    float w = 0;
    for (size_t i = 0; i < t.size();) w += advance(f, next(t, i));
    return w;
}
void text(const std::string& t, float x, float y, Font f, Color c, Align a)
{
    if (a != Left) x -= width(t, f) / (a == Center ? 2 : 1);
    const int base = px(std::floor(y + 0.5f) + BASE[f]);
    for (size_t i = 0; i < t.size();) {
        const unsigned u = next(t, i);
        const Glyph& g = glyph(face(f), f, EM[f], u);
        stamp(g, px(x) + g.ox, base + g.oy, c);
        x += advance(f, u);
    }
}
void icon(int code, float cx, float cy, int size, Color c)
{
    const Glyph& g = glyph(s_icons, 10 + size, size, code);
    stamp(g, px(cx - size / 2.f) + g.ox, px(cy + size / 2.f) + g.oy, c);
}

int density() { return 3; }
int makeImage(const Picture& p)
{
    if (p.w < 1 || p.h < 1) return 0;
    s_images[s_next] = std::make_shared<Picture>(p);
    return s_next++;
}
void freeImage(int id)
{
    s_images.erase(id);
    for (auto it = s_fitted.begin(); it != s_fitted.end();) it = std::get<0>(it->first) == id ? s_fitted.erase(it) : std::next(it);
}
int imageW(int id) { return s_images.count(id) ? s_images[id]->w : 0; }
int imageH(int id) { return s_images.count(id) ? s_images[id]->h : 0; }
void image(int id, float cx, float cy) { imageIn(id, cx - imageW(id) / 6.f, cy - imageH(id) / 6.f, imageW(id) / 3.f, imageH(id) / 3.f, 0, false); }

// Image réduite une fois à sa taille exacte à l'écran, puis gardée : le défilement reste fluide.
void imageIn(int id, float x, float y, float w, float h, float r, bool cover)
{
    auto it = s_images.find(id);
    const int W = px(x + w) - px(x), H = px(y + h) - px(y);
    if (it == s_images.end() || W < 1 || H < 1) return;
    const auto key = std::make_tuple(id, W, H, cover);
    auto f = s_fitted.find(key);
    if (f == s_fitted.end()) {
        const Picture& p = *it->second;
        const float k = cover ? std::min((float)p.w / W, (float)p.h / H) : std::max((float)p.w / W, (float)p.h / H), ox = (p.w - W * k) / 2, oy = (p.h - H * k) / 2;
        std::vector<uint32_t> o((size_t)W * H, 0);
        const int n = std::max(1, std::min(8, (int)std::ceil(k)));  // mesures par pixel et par côté
        for (int j = 0; j < H; j++)
            for (int i = 0; i < W; i++) {
                float c[4] = {0, 0, 0, 0};
                for (int b = 0; b < n; b++)
                    for (int a = 0; a < n; a++) {
                        const float u = ox + (i + (a + 0.5f) / n) * k - 0.5f, v = oy + (j + (b + 0.5f) / n) * k - 0.5f;
                        if (u < -0.5f || v < -0.5f || u > p.w - 0.5f || v > p.h - 0.5f) continue;
                        const float fu = std::max(0.0f, u), fv = std::max(0.0f, v);
                        const int x0 = (int)fu, y0 = (int)fv, x1 = std::min(x0 + 1, p.w - 1), y1 = std::min(y0 + 1, p.h - 1);
                        const uint32_t q[4] = {p.px[(size_t)y0 * p.w + x0], p.px[(size_t)y0 * p.w + x1], p.px[(size_t)y1 * p.w + x0], p.px[(size_t)y1 * p.w + x1]};
                        const float m[4] = {(1 - fu + x0) * (1 - fv + y0), (fu - x0) * (1 - fv + y0), (1 - fu + x0) * (fv - y0), (fu - x0) * (fv - y0)};
                        for (int z = 0; z < 4; z++) {
                            const float al = m[z] * (q[z] >> 24);
                            for (int d = 0; d < 3; d++) c[d] += (q[z] >> (8 * d) & 255) * al;
                            c[3] += al;
                        }
                    }
                if (c[3] <= 0) continue;
                uint32_t v = (uint32_t)std::min(255.0f, c[3] / (n * n) + 0.5f) << 24;
                for (int d = 0; d < 3; d++) v |= (uint32_t)std::min(255.0f, c[d] / c[3] + 0.5f) << (8 * d);
                o[(size_t)j * W + i] = v;
            }
        if (s_fitted.size() > 160) s_fitted.clear();
        f = s_fitted.emplace(key, std::move(o)).first;
    }
    const int X = px(x), Y = px(y);
    const float R = r * S;
    for (int j = std::max(0, cy0 - Y); j < H && Y + j < cy1; j++) {
        uint32_t* l = &s->px[(size_t)(Y + j) * s->w];
        const float dy = std::max(std::max(R - j - 0.5f, j + 0.5f - H + R), 0.0f);
        for (int i = std::max(0, cx0 - X); i < W && X + i < cx1; i++) {
            const uint32_t c = f->second[(size_t)j * W + i];
            unsigned a = c >> 24;
            if (dy > 0) {
                const float dx = std::max(std::max(R - i - 0.5f, i + 0.5f - W + R), 0.0f);
                if (dx > 0) a = (unsigned)(a * std::min(1.0f, std::max(0.0f, R - std::sqrt(dx * dx + dy * dy) + 0.5f)));
            }
            blend(l[X + i], c, a);
        }
    }
}
} // namespace gfx
