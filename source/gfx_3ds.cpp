#include "gfx.h"
#include "card.h"
#include "log.h"
#include <citro2d.h>
#include <cmath>
#include <map>
#include <vector>

namespace gfx {
static C3D_RenderTarget *s_top, *s_right, *s_bottom;
static bool s_eye = false;  // œil droit
static C2D_TextBuf s_buf, s_measure;
static C2D_Font s_fonts[5], s_ico[3];
static float s_scale[5], s_icoScale[3];

// Disques lissés, un par rayon utilisé, dessinés à la bonne taille au premier usage.
constexpr int AW = 512, AH = 512;
static C3D_Tex s_haze;
static C3D_Tex s_atlas, s_soft;  // s_soft : grand disque redimensionné, pour les halos animés
struct Spot { int x, y; };
static std::map<int, Spot> s_spots;  // clé : diamètre
static int s_ax = 0, s_ay = 0, s_ah = 0;

struct Img {
    C3D_Tex tex;
    Tex3DS_SubTexture sub;
};
static std::map<int, Img*> s_images;
static std::vector<Img*> s_dead;
static int s_nextImage = 1;

Color mix(Color a, Color b, float t)
{
    Color o = 0;
    for (int s = 0; s < 32; s += 8) {
        float x = a >> s & 255, y = b >> s & 255;
        o |= (Color)(x + (y - x) * t + 0.5f) << s;
    }
    return o;
}

static inline void poke(C3D_Tex& t, int x, int y, u32 v)
{
    static const u8 M[8] = {0, 1, 4, 5, 16, 17, 20, 21};  // ordre de Morton dans chaque carré de 8x8
    ((u32*)t.data)[((y >> 3) * (t.width >> 3) + (x >> 3)) * 64 + (M[x & 7] | M[y & 7] << 1)] = v;
}

static void paintDisc(C3D_Tex& t, int ox, int oy, int d)
{
    float r = d / 2.0f;
    for (int y = 0; y < d; y++)
        for (int x = 0; x < d; x++) {
            float dx = x + 0.5f - r, dy = y + 0.5f - r, a = std::fmin(1, std::fmax(0, r - std::sqrt(dx * dx + dy * dy) + 0.5f));
            poke(t, ox + x, oy + y, 0xFFFFFF00 | (u32)(a * 255 + 0.5f));
        }
}

static void paintRing(C3D_Tex& t, int ox, int oy, int d)  // cercle d'un pixel d'épaisseur
{
    const float r = d / 2.0f;
    for (int y = 0; y < d; y++)
        for (int x = 0; x < d; x++) {
            const float dx = x + 0.5f - r, dy = y + 0.5f - r, k = r - std::sqrt(dx * dx + dy * dy), a = std::fmin(1, std::fmax(0, std::fmin(k + 0.5f, 1.5f - k)));
            poke(t, ox + x, oy + y, 0xFFFFFF00 | (u32)(a * 255 + 0.5f));
        }
}

static void clearTex(C3D_Tex& t)
{
    for (u32 i = 0; i < (u32)t.width * t.height; i++) ((u32*)t.data)[i] = 0xFFFFFF00;
}

static C2D_Font load(const char* name, float& scale)
{
    char p[48];
    snprintf(p, sizeof(p), "romfs:/fonts/%s.bcfnt", name);
    C2D_Font f = C2D_FontLoad(p);
    if (!f) {
        LOG("police %s absente", name);
        scale = 0.5f;
        return nullptr;
    }
    C2D_FontSetFilter(f, GPU_NEAREST, GPU_NEAREST);
    scale = C2D_FontGetInfo(f)->tglp->cellHeight / 30.0f;  // annule la mise à l'échelle de citro2d : 1 pixel = 1 pixel
    return f;
}

void init()
{
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
    C2D_Init(8192);
    C2D_Prepare();
    s_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    s_right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    s_bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    s_buf = C2D_TextBufNew(4096);
    s_measure = C2D_TextBufNew(1024);
    static const char* F[] = {"small", "body", "title", "big", "clock"};
    static const char* I[] = {"ico20", "ico36", "ico72"};
    for (int i = 0; i < 5; i++) s_fonts[i] = load(F[i], s_scale[i]);
    for (int i = 0; i < 3; i++) s_ico[i] = load(I[i], s_icoScale[i]);
    C3D_TexInit(&s_atlas, AW, AH, GPU_RGBA8);
    C3D_TexSetFilter(&s_atlas, GPU_NEAREST, GPU_NEAREST);
    clearTex(s_atlas);
    C3D_TexFlush(&s_atlas);
    C3D_TexInit(&s_soft, 128, 128, GPU_RGBA8);
    C3D_TexSetFilter(&s_soft, GPU_LINEAR, GPU_LINEAR);
    clearTex(s_soft);
    paintDisc(s_soft, 1, 1, 126);
    C3D_TexFlush(&s_soft);
    C3D_TexInit(&s_haze, 64, 64, GPU_RGBA8);
    C3D_TexSetFilter(&s_haze, GPU_LINEAR, GPU_LINEAR);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            const float dx = (x - 31.5f) / 31, dy = (y - 31.5f) / 31, k = std::fmax(0, 1 - dx * dx - dy * dy);
            poke(s_haze, x, y, 0xFFFFFF00 | (u32)(k * k * 255 + 0.5f));
        }
    C3D_TexFlush(&s_haze);
}

static void bury(Img* i)
{
    C3D_TexDelete(&i->tex);
    delete i;
}

void shutdown()
{
    for (auto& i : s_images) bury(i.second);
    for (auto* i : s_dead) bury(i);
    for (auto f : s_fonts) if (f) C2D_FontFree(f);
    for (auto f : s_ico) if (f) C2D_FontFree(f);
    C3D_TexDelete(&s_atlas);
    C3D_TexDelete(&s_soft);
    C3D_TexDelete(&s_haze);
    C2D_TextBufDelete(s_buf);
    C2D_TextBufDelete(s_measure);
    C2D_Fini();
    C3D_Fini();
}

void begin()
{
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    for (auto* i : s_dead) bury(i);  // le GPU a fini l'image précédente : on peut libérer
    s_dead.clear();
    C2D_TextBufClear(s_buf);
}
void screen(bool top, Color c)
{
    C3D_RenderTarget* t = !top ? s_bottom : s_eye ? s_right : s_top;
    s_eye = false;
    C2D_TargetClear(t, c);
    C2D_SceneBegin(t);
}
float stereo(bool on)
{
    const float v = on && s_right ? osGet3DSliderState() : 0;
    if (gfxIs3D() != (v > 0)) gfxSet3D(v > 0);
    return v;
}
void rightEye() { s_eye = true; }
void end() { C3D_FrameEnd(0); }

static float snap(float v) { return std::floor(v + 0.5f); }

void rect(float x, float y, float w, float h, Color c)
{
    float x0 = snap(x), y0 = snap(y), x1 = snap(x + w), y1 = snap(y + h);
    if (x1 > x0 && y1 > y0) C2D_DrawRectSolid(x0, y0, 0, x1 - x0, y1 - y0, c);
}
void grad(float x, float y, float w, float h, Color a, Color b)
{
    if (h > 0) C2D_DrawRectangle(x, y, 0, w, h, a, a, b, b);
}

void mesh(float x, float y, float w, float h, Color a, Color b, Color c, Color d) { C2D_DrawRectangle(x, y, 0, w, h, a, b, c, d); }

void strip(float x0, float y0, float x1, float y1, float h, Color m, Color e)
{
    for (float k : {-h, h}) {
        C2D_DrawTriangle(x0, y0, m, x1, y1, m, x0, y0 + k, e, 0);
        C2D_DrawTriangle(x1, y1, m, x1, y1 + k, e, x0, y0 + k, e, 0);
    }
}
void shift(float dx, float dy)
{
    C2D_ViewReset();
    if (dx || dy) C2D_ViewTranslate(snap(dx), snap(dy));
}

static bool spot(int d, Spot& s, bool ring = false)
{
    auto it = s_spots.find(ring ? -d : d);
    if (it != s_spots.end()) {
        s = it->second;
        return true;
    }
    if (s_ax + d + 1 > AW) {
        s_ax = 0;
        s_ay += s_ah + 1;
        s_ah = 0;
    }
    if (s_ay + d > AH) return false;
    s = {s_ax, s_ay};
    (ring ? paintRing : paintDisc)(s_atlas, s.x, s.y, d);
    C3D_TexFlush(&s_atlas);
    s_ax += d + 1;
    s_ah = s_ah > d ? s_ah : d;
    s_spots[ring ? -d : d] = s;
    return true;
}

static void blit(C3D_Tex& t, float u, float v, float w, float h, float x, float y, float scale, Color c)
{
    Tex3DS_SubTexture sub = {(u16)w, (u16)h, u / t.width, 1 - v / t.height, (u + w) / t.width, 1 - (v + h) / t.height};
    C2D_Image img = {&t, &sub};
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, c, 1);
    C2D_DrawImageAt(img, x, y, 0, &tint, scale, scale);
}

void glow(float cx, float cy, float r, Color c) { blit(s_soft, 0, 0, 128, 128, cx - r * 64 / 63, cy - r * 64 / 63, r / 63, c); }

void haze(float cx, float cy, float r, Color c) { blit(s_haze, 0, 0, 64, 64, cx - r, cy - r, r / 32, c); }

void disc(float cx, float cy, float r, Color c)
{
    int d = (int)snap(r * 2);
    Spot s;
    if (d < 2) return rect(cx - r, cy - r, r * 2, r * 2, c);
    if (!spot(d, s)) return glow(cx, cy, r, c);
    blit(s_atlas, s.x, s.y, d, d, snap(cx - d / 2.0f), snap(cy - d / 2.0f), 1, c);
}

void round(float x, float y, float w, float h, float r, Color c)
{
    float x1 = snap(x + w), y1 = snap(y + h);
    x = snap(x);
    y = snap(y);
    w = x1 - x;
    h = y1 - y;
    int q = (int)std::fmin(r, std::floor(std::fmin(w, h) / 2));
    Spot s;
    if (q < 1 || !spot(q * 2, s)) return rect(x, y, w, h, c);
    blit(s_atlas, s.x, s.y, q, q, x, y, 1, c);
    blit(s_atlas, s.x + q, s.y, q, q, x1 - q, y, 1, c);
    blit(s_atlas, s.x, s.y + q, q, q, x, y1 - q, 1, c);
    blit(s_atlas, s.x + q, s.y + q, q, q, x1 - q, y1 - q, 1, c);
    rect(x + q, y, w - 2 * q, q, c);
    rect(x, y + q, w, h - 2 * q, c);
    rect(x + q, y1 - q, w - 2 * q, q, c);
}

static void blit2(float u, float v, float q, float x, float y, Color top, Color bottom)  // quart de disque, en dégradé
{
    Tex3DS_SubTexture sub = {(u16)q, (u16)q, u / AW, 1 - v / AH, (u + q) / AW, 1 - (v + q) / AH};
    C2D_Image img = {&s_atlas, &sub};
    C2D_ImageTint t;
    C2D_SetImageTint(&t, C2D_TopLeft, top, 1);
    C2D_SetImageTint(&t, C2D_TopRight, top, 1);
    C2D_SetImageTint(&t, C2D_BotLeft, bottom, 1);
    C2D_SetImageTint(&t, C2D_BotRight, bottom, 1);
    C2D_DrawImageAt(img, x, y, 0, &t, 1, 1);
}
void glass(float x, float y, float w, float h, float r, Color a, Color b, Color ra, Color rb)
{
    const float x1 = snap(x + w), y1 = snap(y + h);
    x = snap(x);
    y = snap(y);
    w = x1 - x;
    h = y1 - y;
    const int q = (int)std::fmin(r, std::floor(std::fmin(w, h) / 2));
    Spot s, o;
    if (q < 2 || !spot(q * 2, s) || !spot(q * 2, o, true)) return round(x, y, w, h, r, mix(a, b, 0.5f));
    const Color m = mix(a, b, q / h), n = mix(a, b, 1 - q / h), rm = mix(ra, rb, q / h), rn = mix(ra, rb, 1 - q / h);
    blit2(s.x, s.y, q, x, y, a, m);
    blit2(s.x + q, s.y, q, x1 - q, y, a, m);
    blit2(s.x, s.y + q, q, x, y1 - q, n, b);
    blit2(s.x + q, s.y + q, q, x1 - q, y1 - q, n, b);
    mesh(x + q, y, w - 2 * q, q, a, a, m, m);
    if (h > 2 * q) mesh(x, y + q, w, h - 2 * q, m, m, n, n);
    mesh(x + q, y1 - q, w - 2 * q, q, n, n, b, b);
    blit2(o.x, o.y, q, x, y, ra, rm);
    blit2(o.x + q, o.y, q, x1 - q, y, ra, rm);
    blit2(o.x, o.y + q, q, x, y1 - q, rn, rb);
    blit2(o.x + q, o.y + q, q, x1 - q, y1 - q, rn, rb);
    rect(x + q, y, w - 2 * q, 1, ra);
    rect(x + q, y1 - 1, w - 2 * q, 1, rb);
    if (h > 2 * q) {
        mesh(x, y + q, 1, h - 2 * q, rm, rm, rn, rn);
        mesh(x1 - 1, y + q, 1, h - 2 * q, rm, rm, rn, rn);
    }
}

void arc(float cx, float cy, float r, float thick, float part, Color c)
{
    int n = (int)(72 * std::fmin(1, std::fmax(0, part)) + 0.5f);
    float in = r - thick;
    for (int i = 0; i < n; i++) {
        float a = i * 6.2831853f / 72, b = (i + 1) * 6.2831853f / 72;
        float sa = std::sin(a), ca = -std::cos(a), sb = std::sin(b), cb = -std::cos(b);
        C2D_DrawTriangle(cx + sa * r, cy + ca * r, c, cx + sb * r, cy + cb * r, c, cx + sa * in, cy + ca * in, c, 0);
        C2D_DrawTriangle(cx + sb * r, cy + cb * r, c, cx + sb * in, cy + cb * in, c, cx + sa * in, cy + ca * in, c, 0);
    }
}

// Titres en japonais, cyrillique... : absents de notre police, on prend celle de la console.
static bool foreign(const std::string& s)
{
    for (unsigned char ch : s)
        if (ch >= 0xC4 && ch != 0xC5 && ch != 0xE2) return true;
    return false;
}
static C2D_Font pick(const std::string& s, Font f, float& scale)
{
    if (s_fonts[f] && !foreign(s)) {
        scale = s_scale[f];
        return s_fonts[f];
    }
    scale = LINE[f] / 30.0f;
    return nullptr;
}

float width(const std::string& s, Font f)
{
    C2D_Text t;
    float w = 0, k;
    C2D_Font font = pick(s, f, k);
    C2D_TextBufClear(s_measure);
    C2D_TextFontParse(&t, font, s_measure, s.c_str());
    C2D_TextGetDimensions(&t, k, k, &w, nullptr);
    return w;
}
void text(const std::string& s, float x, float y, Font f, Color c, Align a)
{
    if (a != Left) x -= width(s, f) / (a == Center ? 2 : 1);
    C2D_Text t;
    float k;
    C2D_Font font = pick(s, f, k);
    C2D_TextFontParse(&t, font, s_buf, s.c_str());
    C2D_DrawText(&t, C2D_WithColor, snap(x), snap(y), 0, k, k, c);
}
void icon(int code, float cx, float cy, int size, Color c)
{
    int i = size >= 72 ? 2 : size >= 36 ? 1 : 0;
    if (!s_ico[i]) return;
    char u[4] = {(char)(0xE0 | code >> 12), (char)(0x80 | (code >> 6 & 63)), (char)(0x80 | (code & 63)), 0};
    C2D_Text t;
    C2D_TextFontParse(&t, s_ico[i], s_buf, u);
    C2D_DrawText(&t, C2D_WithColor, snap(cx - size / 2.0f), snap(cy - size / 2.0f), 0, s_icoScale[i], s_icoScale[i], c);
}

int density() { return 1; }
int makeImage(const Picture& p)
{
    if (p.w < 1 || p.h < 1 || p.w > 512 || p.h > 256) return 0;
    int tw = 8, th = 8;
    while (tw < p.w) tw *= 2;
    while (th < p.h) th *= 2;
    Img* i = new Img;
    if (!C3D_TexInit(&i->tex, tw, th, GPU_RGBA8)) {
        delete i;
        return 0;
    }
    C3D_TexSetFilter(&i->tex, GPU_NEAREST, GPU_NEAREST);
    memset(i->tex.data, 0, i->tex.size);
    for (int y = 0; y < p.h; y++)
        for (int x = 0; x < p.w; x++) poke(i->tex, x, y, __builtin_bswap32(p.px[y * p.w + x]));
    C3D_TexFlush(&i->tex);
    i->sub = {(u16)p.w, (u16)p.h, 0, 1, (float)p.w / tw, 1 - (float)p.h / th};
    s_images[s_nextImage] = i;
    return s_nextImage++;
}
void freeImage(int id)
{
    auto it = s_images.find(id);
    if (it == s_images.end()) return;
    s_dead.push_back(it->second);
    s_images.erase(it);
}
int imageW(int id) { return s_images.count(id) ? s_images[id]->sub.width : 0; }
int imageH(int id) { return s_images.count(id) ? s_images[id]->sub.height : 0; }
void image(int id, float cx, float cy)
{
    auto it = s_images.find(id);
    if (it == s_images.end()) return;
    C2D_Image img = {&it->second->tex, &it->second->sub};
    C2D_DrawImageAt(img, snap(cx - it->second->sub.width / 2.0f), snap(cy - it->second->sub.height / 2.0f), 0);
}
} // namespace gfx
