#pragma once
// Journal sur la carte SD. Ne jamais y écrire de jeton, de cookie ni de clé.
namespace logx {
void init();
void shutdown();
void write(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
}
#define LOG(...) logx::write(__VA_ARGS__)
