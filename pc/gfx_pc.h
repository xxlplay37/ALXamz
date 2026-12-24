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
void aurora(Color base, Color a, Color b);  // fond flou : deux lueurs sur une couleur
void windowInit(); void windowExit(); void windowPresent();
}
