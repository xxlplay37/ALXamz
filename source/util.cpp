#include "util.h"
#include "platform.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

std::string urlEncode(const std::string& s)
{
    static const char* H = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-_.~", c))
            o += (char)c;
        else {
            o += '%';
            o += H[c >> 4];
            o += H[c & 15];
        }
    }
    return o;
}

static int hexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string urlDecode(const std::string& s, bool plusIsSpace)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size() && hexVal(s[i + 1]) >= 0 && hexVal(s[i + 2]) >= 0) {
            o += (char)(hexVal(s[i + 1]) * 16 + hexVal(s[i + 2]));
            i += 2;
        } else
            o += (s[i] == '+' && plusIsSpace) ? ' ' : s[i];
    }
    return o;
}

std::string queryParam(const std::string& s, const std::string& key)
{
    size_t pos = 0;
    while ((pos = s.find(key + "=", pos)) != std::string::npos) {
        if (pos == 0 || s[pos - 1] == '&' || s[pos - 1] == '?') {
            size_t b = pos + key.size() + 1;
            size_t e = s.find_first_of("&# \r\n", b);
            return s.substr(b, e == std::string::npos ? std::string::npos : e - b);
        }
        pos++;
    }
    return "";
}

std::string toHex(const unsigned char* p, size_t n, bool upper)
{
    const char* H = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    std::string o;
    for (size_t i = 0; i < n; i++) {
        o += H[p[i] >> 4];
        o += H[p[i] & 15];
    }
    return o;
}

std::string sha256(const std::string& in)
{
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    auto rot = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    std::string m = in;
    m += (char)0x80;
    while (m.size() % 64 != 56) m += '\0';
    uint64_t bits = (uint64_t)in.size() * 8;
    for (int i = 7; i >= 0; i--) m += (char)(bits >> (i * 8));
    for (size_t o = 0; o < m.size(); o += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; i++) {
            const unsigned char* p = (const unsigned char*)m.data() + o + i * 4;
            w[i] = (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
        }
        for (int i = 16; i < 64; i++)
            w[i] = w[i - 16] + (rot(w[i - 15], 7) ^ rot(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] +
                   (rot(w[i - 2], 17) ^ rot(w[i - 2], 19) ^ (w[i - 2] >> 10));
        uint32_t v[8];
        memcpy(v, h, sizeof(v));
        for (int i = 0; i < 64; i++) {
            uint32_t t1 = v[7] + (rot(v[4], 6) ^ rot(v[4], 11) ^ rot(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
            uint32_t t2 = (rot(v[0], 2) ^ rot(v[0], 13) ^ rot(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 7 * sizeof(uint32_t));
            v[4] += t1;
            v[0] = t1 + t2;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    std::string out;
    for (uint32_t x : h)
        for (int i = 3; i >= 0; i--) out += (char)(x >> (i * 8));
    return out;
}

std::string base64Url(const std::string& s)
{
    static const char* A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string o;
    uint32_t acc = 0;
    int bits = 0;
    for (unsigned char c : s) {
        acc = acc << 8 | c;
        bits += 8;
        while (bits >= 6) {
            bits -= 6;
            o += A[acc >> bits & 63];
        }
    }
    if (bits) o += A[acc << (6 - bits) & 63];
    return o;
}

std::string randomBytes(size_t n)
{
    std::string s(n, '\0');
    if (!platform::randomBytes(&s[0], n)) return "";
    return s;
}

std::string trim(const std::string& s)
{
    size_t b = s.find_first_not_of(" \t\r\n"), e = s.find_last_not_of(" \t\r\n");
    return b == std::string::npos ? "" : s.substr(b, e - b + 1);
}

std::string normalizeCommand(const std::string& in)
{
    std::string s = trim(in);
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = s[i];
        if (c >= 'A' && c <= 'Z')
            s[i] = c + 32;
        else if (c == 0xC3 && i + 1 < s.size()) {  // À..Þ en UTF-8 (sauf ×)
            unsigned char d = s[++i];
            if (d >= 0x80 && d <= 0x9E && d != 0x97) s[i] = d + 0x20;
        }
    }
    if (s.compare(0, 5, "alexa") == 0 && (s.size() == 5 || strchr(" ,.!", s[5]))) {
        size_t b = s.find_first_not_of(" ,.!", 5);
        s = b == std::string::npos ? "" : s.substr(b);
    }
    while (!s.empty() && strchr(" .!?,", s.back())) s.pop_back();
    return s;
}

std::string pcmToWav(const std::string& pcm, unsigned rate)
{
    std::string w;
    auto u32 = [&](uint32_t v) { w.append((const char*)&v, 4); };
    auto u16 = [&](uint16_t v) { w.append((const char*)&v, 2); };
    w.reserve(44 + pcm.size());
    w += "RIFF"; u32(36 + pcm.size()); w += "WAVEfmt "; u32(16);
    u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
    w += "data"; u32(pcm.size());
    return w + pcm;
}

long long isoToMs(const std::string& s)
{
    int y, mo, d, h, mi, se, n = 0;
    if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d%n", &y, &mo, &d, &h, &mi, &se, &n) != 6) return 0;
    // Jours depuis 1970 (calendrier grégorien).
    int a = y - (mo <= 2), era = a / 400, yoe = a - era * 400;
    int doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long long days = era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    long long t = ((days * 24 + h) * 60 + mi) * 60 + se;
    size_t p = s.find_first_of("+-", n);
    int oh = 0, om = 0;
    if (p != std::string::npos && (sscanf(s.c_str() + p + 1, "%2d:%2d", &oh, &om) == 2 || sscanf(s.c_str() + p + 1, "%2d%2d", &oh, &om) == 2))
        t += (s[p] == '-' ? 1 : -1) * (oh * 60 + om) * 60;
    return t * 1000;
}

std::string jsonEscape(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if ((unsigned char)c >= 32) o += c;
    }
    return o;
}
