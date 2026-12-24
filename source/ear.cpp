#include "ear.h"
#include <algorithm>
#include <cmath>

constexpr int RATE = 16000, PREROLL = RATE / 4, MAX_SAY = RATE * 12;

void Ear::begin(bool preroll, int patience)
{
    patience_ = patience;
    said_.clear();
    if (preroll) said_ = last_;
    skip_ = preroll ? RATE * 3 / 10 : RATE * 15 / 100;  // la fin du mot « Alexa », ou l'écho de sa voix, ne compte pas comme une phrase
    last_.clear();
    rec_ = true;
    spoke_ = finish_ = false;
    quiet_ = 0;
}

void Ear::finish() { finish_ = true; }

void Ear::cancel()
{
    rec_ = false;
    said_.clear();
    wake.reset();
}

std::string Ear::take()
{
    std::string s((const char*)said_.data(), said_.size() * 2);
    said_.clear();
    return s;
}

Ear::Event Ear::feed(const int16_t* pcm, int n)
{
    if (n <= 0) return None;
    double sum = 0;
    for (int i = 0; i < n; i++) sum += (double)pcm[i] * pcm[i];
    float rms = std::sqrt(sum / n);
    level_ = level_ * 0.6f + std::min(1.0f, rms / 6000.0f) * 0.4f;
    // Bruit de fond : descend vite, remonte lentement.
    noise_ = rms < noise_ ? noise_ * 0.8f + rms * 0.2f : noise_ * (1 + 0.15f * n / RATE);
    noise_ = std::min(std::max(noise_, 20.0f), 1500.0f);

    if (!rec_) {
        if (muted || !wakeOn) return None;
        last_.insert(last_.end(), pcm, pcm + n);
        if ((int)last_.size() > PREROLL) last_.erase(last_.begin(), last_.end() - PREROLL);
        return wake.feed(pcm, n) ? Woke : None;
    }

    said_.insert(said_.end(), pcm, pcm + n);
    if (skip_ > 0) skip_ -= n;
    else if (rms > std::max(noise_ * 3, 160.0f)) {
        spoke_ = true;
        quiet_ = 0;
    } else
        quiet_ += n;

    bool end = finish_ || (int)said_.size() >= MAX_SAY || (spoke_ && quiet_ > RATE * 9 / 10);
    if (!end && !(!spoke_ && quiet_ > RATE * patience_)) return None;
    rec_ = false;
    wake.reset();
    // Un bouton maintenu vaut confirmation : on envoie même une voix très basse.
    if (!spoke_ && !(finish_ && (int)said_.size() > RATE * 6 / 10)) {
        said_.clear();
        return Silent;
    }
    return Done;
}
