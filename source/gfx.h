#pragma once
// Dessin de base. Deux versions : gfx_3ds.cpp (citro2d) et tests/gfx_host.cpp (aperçu PNG sur PC).
// Tout est dessiné à sa taille exacte et sur des pixels entiers : rien n'est redimensionné, donc rien n'est flou.
#include <cstdint>
#include <string>
struct Picture;
namespace gfx {
typedef uint32_t Color;
constexpr Color rgb(int r, int g, int b, int a = 255) { return (Color)r | (Color)g << 8 | (Color)b << 16 | (Color)a << 24; }
constexpr Color alpha(Color c, int a) { return (c & 0xFFFFFF) | (Color)a << 24; }
Color mix(Color a, Color b, float t);
enum Align { Left, Center, Right };
enum Font { Small, Body, Title, Big, Clock };  // hauteurs de ligne : 15, 18, 24, 44, 95 px (Big et Clock : chiffres seulement)
constexpr int LINE[] = {15, 18, 24, 44, 95};

void init();
void shutdown();
void begin();
void screen(bool top, Color clear);
void end();
float stereo(bool on);  // relief : position du curseur 3D, de 0 à 1 ; 0 s'il est coupé
void rightEye();        // l'écran du haut suivant est dessiné pour l'œil droit

void rect(float x, float y, float w, float h, Color c);
void grad(float x, float y, float w, float h, Color top, Color bottom);
void mesh(float x, float y, float w, float h, Color tl, Color tr, Color bl, Color br);  // une couleur par coin
void disc(float cx, float cy, float r, Color c);
void glow(float cx, float cy, float r, Color c);                   // disque dont la taille change sans arrêt (animations)
void strip(float x0, float y0, float x1, float y1, float half, Color middle, Color edge);  // morceau de ruban, dégradé du centre vers les bords
void shift(float dx, float dy);  // décale tout ce qui suit (animations) ; 0, 0 : retour à la normale
// Plaque de verre : dégradé de haut en bas, et liseré clair d'un pixel.
void glass(float x, float y, float w, float h, float r, Color top, Color bottom, Color rimTop, Color rimBottom);
void haze(float cx, float cy, float r, Color c);                   // tache ronde aux bords très doux
void round(float x, float y, float w, float h, float r, Color c);  // rectangle à coins arrondis
void arc(float cx, float cy, float r, float thick, float part, Color c);  // anneau partiel, part de 0 à 1
void text(const std::string& s, float x, float y, Font f, Color c, Align a = Left);
float width(const std::string& s, Font f);
void icon(int code, float cx, float cy, int size, Color c);  // size : 20, 36 ou 72

int density();  // pixels réels par pixel d'interface
int makeImage(const Picture& p);  // 0 si impossible
void freeImage(int id);
void image(int id, float cx, float cy);  // centrée
int imageW(int id);
int imageH(int id);
}
