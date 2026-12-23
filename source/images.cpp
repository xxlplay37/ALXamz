#include "images.h"
#include "log.h"
#include "net.h"
#include <cmath>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_image.h"
#pragma GCC diagnostic pop

namespace images {
bool decode(const std::string& d, int maxW, int maxH, int r, Picture& out)
{
    int w = 0, h = 0, n = 0;
    const stbi_uc* p = (const stbi_uc*)d.data();
    if (!stbi_info_from_memory(p, d.size(), &w, &h, &n) || w > 2400 || h > 2400) {
        LOG("image: refusee (%dx%d)", w, h);
        return false;
    }
    stbi_uc* s = stbi_load_from_memory(p, d.size(), &w, &h, &n, 4);
    if (!s) return false;
    float k = std::fmin(1, std::fmin((float)maxW / w, (float)maxH / h));
    out.w = std::fmax(1, std::floor(w * k + 0.5f));
    out.h = std::fmax(1, std::floor(h * k + 0.5f));
    out.px.assign(out.w * out.h, 0);
    // Moyenne exacte des pixels couverts : réduction nette, sans crénelage.
    for (int y = 0; y < out.h; y++) {
        float y0 = (float)y * h / out.h, y1 = (float)(y + 1) * h / out.h;
        for (int x = 0; x < out.w; x++) {
            float x0 = (float)x * w / out.w, x1 = (float)(x + 1) * w / out.w, sum[4] = {0, 0, 0, 0}, area = 0;
            for (int j = (int)y0; j < h && j < y1; j++) {
                float wy = std::fmin(j + 1, y1) - std::fmax(j, y0);
                for (int i = (int)x0; i < w && i < x1; i++) {
                    float a = wy * (std::fmin(i + 1, x1) - std::fmax(i, x0));
                    const stbi_uc* q = s + (j * w + i) * 4;
                    float al = a * q[3];
                    for (int c = 0; c < 3; c++) sum[c] += q[c] * al;
                    sum[3] += al;
                    area += a;
                }
            }
            float al = area > 0 ? sum[3] / area : 0;
            float dx = std::fmax(std::fmax(r - x - 0.5f, x + 0.5f - out.w + r), 0), dy = std::fmax(std::fmax(r - y - 0.5f, y + 0.5f - out.h + r), 0);
            float edge = r ? std::fmin(1, std::fmax(0, r - std::sqrt(dx * dx + dy * dy) + 0.5f)) : 1;
            uint32_t v = (uint32_t)(al * edge + 0.5f) << 24;
            if (sum[3] > 0)
                for (int c = 0; c < 3; c++) v |= (uint32_t)std::fmin(255, sum[c] / sum[3] + 0.5f) << (8 * c);
            out.px[y * out.w + x] = v;
        }
    }
    stbi_image_free(s);
    return true;
}

bool load(const std::string& url, int maxW, int maxH, int r, Picture& out)
{
    if (url.compare(0, 4, "http") != 0) return false;
    net::Request q;
    q.url = url;
    q.timeoutS = 15;
    q.media = true;
    net::Response a = net::send(q);
    return a.ok() && decode(a.body, maxW, maxH, r, out);
}
} // namespace images
