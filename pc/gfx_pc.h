#pragma once
#include "gfx.h"
#include <vector>
namespace gfx {
struct Surface { int w = 0, h = 0; std::vector<uint32_t> px; };  // R | G<<8 | B<<16 | A<<24
extern Surface surface;                 // toute la fenêtre
void resize(int w, int h, float scale);
float scale();
float viewW(); float viewH();           // taille en unités d'interface
void clip(float x, float y, float w, float h); void unclip();
void imageIn(int id, float x, float y, float w, float h, float r, bool cover);  // dans un cadre ; cover : le remplit en coupant
void roundGrad(float x, float y, float w, float h, float r, Color top, Color bottom);
void aurora(Color base, Color a, Color b, Color c);  // fond flou : trois lueurs sur une couleur
void stroke(float x, float y, float w, float h, float r, float thick, Color c);
// Verre : flou de ce qui est derrière, teinte, reflet et légère déformation sur les bords.
void frosted(float x, float y, float w, float h, float r, Color tint, bool light);
// Ruban lumineux : ys = hauteur du centre pour chaque pixel de large, power = force à cet endroit (0 à 1). add : lumière ajoutée au fond.
void ribbon(float x, const std::vector<float>& ys, const std::vector<float>& power, float thick, float halo, Color core, Color glow, bool add);
void slideOut(const std::vector<uint32_t>& before, float x, float y, float w, float h, float r, float to);  // morceau de l'image précédente, redessiné plus loin
void crossfade(const std::vector<uint32_t>& before, float keep);  // mélange avec l'image précédente, dans la zone de dessin
void pool(float cx, float cy, float r, Color c);  // tache ronde très douce
void orb(float cx, float cy, float r, float t, float amp, const Color c[4], float strength);
void windowInit(); void windowExit(); void windowPresent();
}
