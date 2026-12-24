// Version PC de gfx.h : dessine dans une image (aperçu approximatif, la police n'est pas celle de la 3DS).
#include "../source/card.h"
#include "../source/gfx.h"
#include <map>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"  // github.com/nothings/stb, à placer dans le dossier -I
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
namespace gfx {
static uint8_t px[2][240][400][3];
static int cur = 0;
struct F { stbtt_fontinfo i; std::vector<uint8_t> d; };
static F bold, semi, ico;
static const float EM[] = {8 * 4 / 3.f, 10 * 4 / 3.f, 13 * 4 / 3.f, 24 * 4 / 3.f, 52 * 4 / 3.f};
static const int BASE[] = {11, 14, 18, 33, 71};
static std::map<int, Picture> pics;
static void load(F& f, const char* n) { std::string p = std::string(getenv("FONTS")) + n; FILE* h = fopen(p.c_str(), "rb"); f.d.resize(1 << 21); f.d.resize(fread(f.d.data(), 1, f.d.size(), h)); fclose(h); stbtt_InitFont(&f.i, f.d.data(), 0); }
Color mix(Color a, Color b, float t) { Color o = 0; for (int s = 0; s < 32; s += 8) { float x = a >> s & 255, y = b >> s & 255; o |= (Color)(x + (y - x) * t + .5f) << s; } return o; }
static int ox = 0, oy = 0;
static void put(int x, int y, Color c, float cov) { x += ox; y += oy; if (x < 0 || y < 0 || x >= (cur ? 320 : 400) || y >= 240) return; float a = cov * (c >> 24) / 255; for (int i = 0; i < 3; i++) px[cur][y][x][i] = px[cur][y][x][i] * (1 - a) + (c >> (8 * i) & 255) * a + .5f; }
void init() { load(bold, "Nunito-Bold.ttf"); load(semi, "Nunito-SemiBold.ttf"); load(ico, "MaterialIconsRound.otf"); }
void shutdown() {} void begin() {} void end() {}
void screen(bool top, Color c) { cur = !top; rect(0, 0, 400, 240, c); }
void rect(float x, float y, float w, float h, Color c) { for (int j = floorf(y + .5f); j < floorf(y + h + .5f); j++) for (int i = floorf(x + .5f); i < floorf(x + w + .5f); i++) put(i, j, c, 1); }
void grad(float x, float y, float w, float h, Color a, Color b) { for (int j = floorf(y + .5f); j < floorf(y + h + .5f); j++) for (int i = x; i < x + w; i++) put(i, j, mix(a, b, (j - y) / h < 0 ? 0 : (j - y) / h), 1); }
void mesh(float x, float y, float w, float h, Color a, Color b, Color c, Color d) { for (int j = floorf(y + .5f); j < floorf(y + h + .5f); j++) for (int i = floorf(x + .5f); i < floorf(x + w + .5f); i++) { float u = fminf(1, fmaxf(0, (i + .5f - x) / w)), v = fminf(1, fmaxf(0, (j + .5f - y) / h)); put(i, j, mix(mix(a, b, u), mix(c, d, u), v), 1); } }
void round(float x, float y, float w, float h, float r, Color c) { r = fminf(r, fminf(w, h) / 2); for (int j = y - 1; j <= y + h; j++) for (int i = x - 1; i <= x + w; i++) { float dx = fmaxf(fmaxf(x + r - i - .5f, i + .5f - x - w + r), 0), dy = fmaxf(fmaxf(y + r - j - .5f, j + .5f - y - h + r), 0); float d = r - sqrtf(dx * dx + dy * dy) + .5f; if (i + .5f < x || i + .5f > x + w || j + .5f < y || j + .5f > y + h) continue; put(i, j, c, fminf(1, fmaxf(0, d))); } }
void disc(float cx, float cy, float r, Color c) { round(cx - r, cy - r, 2 * r, 2 * r, r, c); }
void glow(float cx, float cy, float r, Color c) { disc(cx, cy, r, c); }
float stereo(bool on) { return on && getenv("RELIEF") ? 1 : 0; }
void rightEye() {}
void shift(float dx, float dy) { ox = floorf(dx + .5f); oy = floorf(dy + .5f); }
void strip(float x0, float y0, float x1, float y1, float h, Color m, Color e) { for (int i = floorf(x0); i < floorf(x1); i++) { float yc = y0 + (y1 - y0) * (i + .5f - x0) / (x1 - x0); for (int j = yc - h; j <= yc + h; j++) { float d = fabsf(j + .5f - yc) / h; if (d < 1) put(i, j, mix(m, e, d), 1); } } }
void glass(float x, float y, float w, float h, float r, Color a, Color b, Color ra, Color rb) { x = floorf(x + .5f); y = floorf(y + .5f); w = floorf(w + .5f); h = floorf(h + .5f); r = floorf(fminf(r, fminf(w, h) / 2)); for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) { float dx = fmaxf(fmaxf(x + r - i - .5f, i + .5f - x - w + r), 0), dy = fmaxf(fmaxf(y + r - j - .5f, j + .5f - y - h + r), 0), k = r - sqrtf(dx * dx + dy * dy), t = (j + .5f - y) / h; if (dx <= 0 || dy <= 0) k = fminf(fminf(i + .5f - x, x + w - i - .5f), fminf(j + .5f - y, y + h - j - .5f)); put(i, j, mix(a, b, t), fminf(1, fmaxf(0, k + .5f))); put(i, j, mix(ra, rb, t), fminf(1, fmaxf(0, fminf(k + .5f, 1.5f - k)))); } }
void haze(float cx, float cy, float r, Color c) { for (int j = cy - r; j <= cy + r; j++) for (int i = cx - r; i <= cx + r; i++) { float dx = (i + .5f - cx) / r, dy = (j + .5f - cy) / r, k = fmaxf(0, 1 - dx * dx - dy * dy); put(i, j, c, k * k); } }
void arc(float cx, float cy, float r, float t, float part, Color c) { for (int j = cy - r; j <= cy + r; j++) for (int i = cx - r; i <= cx + r; i++) { float dx = i + .5f - cx, dy = j + .5f - cy, d = sqrtf(dx * dx + dy * dy), a = atan2f(dx, -dy) / 6.2831853f; if (a < 0) a += 1; if (d <= r && d >= r - t && a <= part) put(i, j, c, 1); } }
static float walk(F& f, float em, float base, const std::string& s, float x, float y, Color c, bool draw) { float sc = stbtt_ScaleForMappingEmToPixels(&f.i, em); for (size_t i = 0; i < s.size();) { unsigned u = (uint8_t)s[i++]; int n = u >= 0xF0 ? 3 : u >= 0xE0 ? 2 : u >= 0xC0 ? 1 : 0; if (n) { u &= 0x3F >> n; while (n-- && i < s.size()) u = u << 6 | (s[i++] & 63); } int adv, lsb; stbtt_GetCodepointHMetrics(&f.i, u, &adv, &lsb); if (draw) { int w, h, ox, oy; uint8_t* b = stbtt_GetCodepointBitmap(&f.i, sc, sc, u, &w, &h, &ox, &oy); for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) put(x + ox + k, y + base + oy + j, c, b[j * w + k] / 255.f); if (b) stbtt_FreeBitmap(b, nullptr); } x += roundf(adv * sc); } return x; }
static F& font(Font f) { return f == Body ? semi : bold; }
float width(const std::string& s, Font f) { return walk(font(f), EM[f], BASE[f], s, 0, 0, 0, false); }
void text(const std::string& s, float x, float y, Font f, Color c, Align a) { if (a) x -= width(s, f) / (a == Center ? 2 : 1); walk(font(f), EM[f], BASE[f], s, floorf(x + .5f), floorf(y + .5f), c, true); }
void icon(int code, float cx, float cy, int size, Color c) { char u[4] = {(char)(0xE0 | code >> 12), (char)(0x80 | (code >> 6 & 63)), (char)(0x80 | (code & 63)), 0}; walk(ico, size, size, u, floorf(cx - size / 2.f + .5f), floorf(cy - size / 2.f + .5f), c, true); }
int makeImage(const Picture& p) { pics[pics.size() + 1] = p; return pics.size(); } void freeImage(int) {}
int imageW(int id) { return pics[id].w; } int imageH(int id) { return pics[id].h; }
void image(int id, float cx, float cy) { Picture& p = pics[id]; for (int j = 0; j < p.h; j++) for (int i = 0; i < p.w; i++) put(cx - p.w / 2 + i, cy - p.h / 2 + j, p.px[j * p.w + i], 1); }
static std::vector<uint8_t> sheet; static int cols = 0, shots = 0;
void shot() { sheet.resize(++shots * 0 + (size_t)((shots + 2) / 3) * 490 * 1230 * 3, 90); int n = shots - 1, X = n % 3 * 410, Y = n / 3 * 490; for (int j = 0; j < 480; j++) for (int i = 0; i < 400; i++) { int s = j >= 240, xx = i - (s ? 40 : 0); if (s && (xx < 0 || xx >= 320)) continue; for (int k = 0; k < 3; k++) sheet[((Y + j) * 1230 + X + i) * 3 + k] = px[s][j - s * 240][xx][k]; } (void)cols; }
void save(const char* p) { stbi_write_png(p, 1230, (shots + 2) / 3 * 490, 3, sheet.data(), 1230 * 3); }
}
