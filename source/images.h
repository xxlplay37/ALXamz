#pragma once
#include "card.h"
namespace images {
// Télécharge une image JPEG ou PNG et la réduit à maxW x maxH au plus (coins arrondis de rayon r). Bloquant.
bool load(const std::string& url, int maxW, int maxH, int r, Picture& out);
bool decode(const std::string& data, int maxW, int maxH, int r, Picture& out);
}
