#pragma once
#include <string>
// Journal sur la carte SD. Ne jamais y écrire de jeton, de cookie ni de clé.
namespace logx {
void init();
void shutdown();
std::string recent();  // dernières lignes, pour les lire depuis un téléphone
void write(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
}
#define LOG(...) logx::write(__VA_ARGS__)
