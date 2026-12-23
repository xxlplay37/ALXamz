#pragma once
// Détection du mot « Alexa » sur la console, sans Internet.
// Modèle : micro-wake-word-models (ESPHome, Apache 2.0). Analyse du son : microfrontend de TensorFlow (Apache 2.0).
#include <cstdint>

class WakeWord {
public:
    WakeWord();
    ~WakeWord();
    void reset();
    // Son 16 kHz mono. true quand « Alexa » vient d'être reconnu.
    bool feed(const int16_t* pcm, int n);
    void setThreshold(float t) { threshold_ = t; }
    float lastScore() const { return avg_; }

private:
    struct Impl;
    Impl* p_;
    float threshold_ = 0.9f, avg_ = 0;
    float step();
};
