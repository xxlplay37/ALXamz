#pragma once
#include <string>

std::string urlEncode(const std::string& s);
std::string urlDecode(const std::string& s, bool plusIsSpace = true);
// Valeur du paramètre `key` dans "a=1&b=2" (brute, encore encodée). "" si absent.
std::string queryParam(const std::string& s, const std::string& key);
std::string toHex(const unsigned char* p, size_t n, bool upper);
std::string sha256(const std::string& s);        // 32 octets bruts
std::string base64Url(const std::string& s);     // sans '='
std::string randomBytes(size_t n);
std::string trim(const std::string& s);
// Nettoie une phrase pour Alexa : minuscules (accents compris), sans « alexa, » au début ni ponctuation finale.
std::string normalizeCommand(const std::string& s);
std::string pcmToWav(const std::string& pcm, unsigned rate);
long long isoToMs(const std::string& iso);  // "2026-12-23T18:00:00+0000" -> ms UTC, 0 si illisible
std::string jsonEscape(const std::string& s);
