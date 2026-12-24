#include "surround.h"
#include <cmath>
#include <cstring>
#include <initializer_list>

void Surround::set(int level) { level_ = level < 0 ? 0 : level > 3 ? 3 : level; }

void Surround::run(float* x, int frames)
{
    static const float AMOUNT[] = {0, 0.5f, 0.78f, 1}, REAR[] = {0, 0.55f, 0.85f, 1.15f};
    if (!level_ && mix_ <= 0) return;  // coupé : le son n'est pas touché
    auto lp = [&](int i, float in, float k) { return low_[i] += (in - low_[i]) * k; };  // filtre passe-bas simple
    const float want = AMOUNT[level_], rear = REAR[level_ ? level_ : 1];
    for (int i = 0; i < frames; i++) {
        const float L = x[i * 2], R = x[i * 2 + 1], M = (L + R) * 0.5f, S = (L - R) * 0.5f;
        auto ago = [&](const float* b, int n) { return b[(at_ - n) & (N - 1)]; };
        // Six voies
        l_[at_] = L - 0.35f * M;
        r_[at_] = R - 0.35f * M;
        m_[at_] = M;
        sl_[at_] = S + 0.22f * L;
        sr_[at_] = -S + 0.22f * R;
        const float centre = 0.5f * M, bass = lp(0, lp(1, M, 0.0155f), 0.0155f) * 0.35f;  // coupure vers 120 Hz
        // Avant, à 30° : l'autre oreille entend un peu plus tard (0,26 ms) et plus sourd
        float a = l_[at_] + 0.52f * lp(2, ago(r_, 12), 0.28f), b = r_[at_] + 0.52f * lp(3, ago(l_, 12), 0.28f);
        // Arrière, à 110° : retardé de 13 et 17 ms pour se détacher de l'avant
        const float bl = lp(4, ago(sl_, 624), 0.62f), br = lp(5, ago(sr_, 816), 0.62f);
        a += rear * (bl + 0.42f * lp(6, ago(sr_, 816 + 31), 0.15f));
        b += rear * (br + 0.42f * lp(7, ago(sl_, 624 + 31), 0.15f));
        // Premiers échos d'une pièce : le son sort de la tête
        a += rear * (0.13f * lp(8, ago(m_, 1010), 0.35f) + 0.09f * lp(9, ago(r_, 1730), 0.30f));
        b += rear * (0.13f * lp(10, ago(m_, 1210), 0.35f) + 0.09f * lp(11, ago(l_, 1530), 0.30f));
        at_ = (at_ + 1) & (N - 1);
        a = 0.74f * (a + centre + bass);
        b = 0.74f * (b + centre + bass);
        mix_ += (want - mix_) * 0.0004f;
        if (!level_ && mix_ < 0.0005f) mix_ = 0;
        auto soft = [](float v) { const float h = std::fabs(v); return h < 0.85f ? v : std::copysign(0.85f + 0.15f * std::tanh((h - 0.85f) / 0.15f), v); };  // jamais de saturation dure
        x[i * 2] = soft(L + (a - L) * mix_);
        x[i * 2 + 1] = soft(R + (b - R) * mix_);
    }
    if (mix_ == 0) {
        for (auto* p : {l_, r_, m_, sl_, sr_}) memset(p, 0, sizeof(l_));
        memset(low_, 0, sizeof(low_));
    }
}

void Upmix::run(const float* x, float* o, int frames)
{
    for (int i = 0; i < frames; i++, o += 6) {
        const float L = x[i * 2], R = x[i * 2 + 1], M = (L + R) * 0.5f, S = (L - R) * 0.5f;
        auto lp = [&](int k, float in, float a) { return low_[k] += (in - low_[k]) * a; };
        o[0] = 0.85f * (L - 0.3f * M);
        o[1] = 0.85f * (R - 0.3f * M);
        o[2] = 0.6f * M;                                                // voix et solistes
        o[3] = 0.7f * lp(0, lp(1, M, 0.0155f), 0.0155f);                // sous 120 Hz
        // Arrière : l'ambiance (ce qui diffère entre gauche et droite), un peu en retard pour que l'avant reste devant
        l_[at_] = 0.6f * S + 0.2f * L;
        r_[at_] = -0.6f * S + 0.2f * R;
        o[4] = lp(2, l_[(at_ - 576) & (N - 1)], 0.62f);
        o[5] = lp(3, r_[(at_ - 720) & (N - 1)], 0.62f);
        at_ = (at_ + 1) & (N - 1);
    }
}
