#include "wakeword.h"
#include "micro/frontend.h"
#include "micro/frontend_util.h"
#include "micro/wake_model.h"

#include <cmath>
#include <cstring>

using namespace wakemodel;

struct WakeWord::Impl {
    FrontendConfig cfg;
    FrontendState fe;
    // Mémoires glissantes du réseau (temps, canaux), en entiers 8 bits comme dans le modèle.
    int8_t in[5][40], a[5][32], b[9][64], c[13][64], d[21][64], e[5][64];
    int fresh, warm, cool;  // images depuis la dernière étape ; étapes de démarrage ; étapes de silence après détection
    float hist[5];
    int hp;
};

static inline int8_t quant(int32_t acc, float m, int zp)
{
    float v = acc * m;
    int q = (int)(v >= 0 ? v + 0.5f : v - 0.5f) + zp;
    return q < -128 ? -128 : q > 127 ? 127 : q;
}

template <int T, int C>
static void push(int8_t (&s)[T][C], const int8_t* x)
{
    memmove(s[0], s[1], (T - 1) * C);
    memcpy(s[T - 1], x, C);
}

template <int T, int C>
static void depthwise(const int8_t (&s)[T][C], const int8_t* w, const int32_t* bias, const float* m, int iz, int oz, int8_t* out)
{
    int32_t acc[C];
    memcpy(acc, bias, sizeof(acc));
    for (int t = 0; t < T; t++)
        for (int c = 0; c < C; c++) acc[c] += (s[t][c] - iz) * w[t * C + c];
    for (int c = 0; c < C; c++) out[c] = quant(acc[c], m[c], oz);
}

static void dense(const int8_t* x, int n, const int8_t* w, const int32_t* bias, const float* m, int iz, int oz, int8_t* out, int outN)
{
    for (int o = 0; o < outN; o++) {
        int32_t acc = bias[o];
        for (int i = 0; i < n; i++) acc += (x[i] - iz) * w[i];
        w += n;
        out[o] = quant(acc, m[o], oz);
    }
}

WakeWord::WakeWord() : p_(new Impl)
{
    FrontendConfig& c = p_->cfg;
    c = FrontendConfig();
    // Réglages utilisés à l'entraînement du modèle : ne pas changer.
    c.window.size_ms = 30;
    c.window.step_size_ms = 10;
    c.filterbank.num_channels = 40;
    c.filterbank.lower_band_limit = 125.0f;
    c.filterbank.upper_band_limit = 7500.0f;
    c.noise_reduction.smoothing_bits = 10;
    c.noise_reduction.even_smoothing = 0.025f;
    c.noise_reduction.odd_smoothing = 0.06f;
    c.noise_reduction.min_signal_remaining = 0.05f;
    c.pcan_gain_control.enable_pcan = 1;
    c.pcan_gain_control.strength = 0.95f;
    c.pcan_gain_control.offset = 80.0f;
    c.pcan_gain_control.gain_bits = 21;
    c.log_scale.enable_log = 1;
    c.log_scale.scale_shift = 6;
    FrontendPopulateState(&c, &p_->fe, 16000);
    reset();
}

WakeWord::~WakeWord()
{
    FrontendFreeStateContents(&p_->fe);
    delete p_;
}

void WakeWord::reset()
{
    Impl& s = *p_;
    memset(s.in, -128, sizeof(s.in));
    memset(s.a, -128, sizeof(s.a));
    memset(s.b, -128, sizeof(s.b));
    memset(s.c, -128, sizeof(s.c));
    memset(s.d, -128, sizeof(s.d));
    memset(s.e, -128, sizeof(s.e));
    memset(s.hist, 0, sizeof(s.hist));
    s.fresh = s.warm = s.cool = s.hp = 0;
    avg_ = 0;
}

float WakeWord::step()
{
    Impl& s = *p_;
    int8_t x[64], y[64];
    dense(s.in[0], 5 * 40, conv0_w, conv0_b, conv0_m, conv0_iz, conv0_oz, x, 32);
    push(s.a, x);
    depthwise(s.a, dw1_w, dw1_b, dw1_m, dw1_iz, dw1_oz, y);
    dense(y, 32, pw1_w, pw1_b, pw1_m, pw1_iz, pw1_oz, x, 64);
    push(s.b, x);
    depthwise(s.b, dw2_w, dw2_b, dw2_m, dw2_iz, dw2_oz, y);
    dense(y, 64, pw2_w, pw2_b, pw2_m, pw2_iz, pw2_oz, x, 64);
    push(s.c, x);
    depthwise(s.c, dw3_w, dw3_b, dw3_m, dw3_iz, dw3_oz, y);
    dense(y, 64, pw3_w, pw3_b, pw3_m, pw3_iz, pw3_oz, x, 64);
    push(s.d, x);
    depthwise(s.d, dw4_w, dw4_b, dw4_m, dw4_iz, dw4_oz, y);
    dense(y, 64, pw4_w, pw4_b, pw4_m, pw4_iz, pw4_oz, x, 64);
    push(s.e, x);
    int8_t o;
    dense(s.e[0], 5 * 64, fc_w, fc_b, fc_m, fc_iz, fc_oz, &o, 1);
    return 1.0f / (1.0f + std::exp(-(o - fc_oz) * fc_scale));
}

bool WakeWord::feed(const int16_t* pcm, int n)
{
    Impl& s = *p_;
    bool hit = false;
    while (n > 0) {
        size_t used = 0;
        FrontendOutput f = FrontendProcessSamples(&s.fe, pcm, n, &used);
        pcm += used;
        n -= (int)used;
        if (!f.size) {
            if (!used) break;
            continue;
        }
        int8_t row[40];
        for (int i = 0; i < 40; i++) {
            int v = (f.values[i] * 256 + 333) / 666 - 128;  // même conversion qu'ESPHome
            row[i] = v > 127 ? 127 : v;
        }
        push(s.in, row);
        if (++s.fresh < 3) continue;  // le réseau avance par pas de 3 images (30 ms)
        s.fresh = 0;
        s.hist[s.hp] = step();
        s.hp = (s.hp + 1) % 5;
        avg_ = 0;
        for (float h : s.hist) avg_ += h / 5;
        if (s.warm < 25) {  // laisse la réduction de bruit se régler
            s.warm++;
            continue;
        }
        if (s.cool > 0) s.cool--;
        else if (avg_ > threshold_) {
            hit = true;
            s.cool = 40;  // environ 1,2 s
        }
    }
    return hit;
}
