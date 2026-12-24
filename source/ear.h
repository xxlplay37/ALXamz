#pragma once
// Écoute : mot magique, puis enregistrement de la phrase avec arrêt automatique au silence.
// Aucune dépendance à la 3DS (testé sur PC). Son attendu : 16 kHz mono 16 bits.
#include "wakeword.h"
#include <cstdint>
#include <string>
#include <vector>

class Ear {
public:
    enum Event { None, Woke, Done, Silent };  // Done : phrase prête ; Silent : personne n'a parlé
    WakeWord wake;
    bool wakeOn = false, muted = false;

    void begin(bool preroll, int patience = 5);  // patience : secondes sans parler avant d'abandonner ; commence une phrase ; preroll : garde le dernier quart de seconde
    void finish();             // bouton relâché
    void cancel();
    Event feed(const int16_t* pcm, int n);
    bool recording() const { return rec_; }
    float level() const { return level_; }
    float seconds() const { return said_.size() / 16000.0f; }
    std::string take();        // PCM 16 kHz, vide la phrase

private:
    bool rec_ = false, spoke_ = false, finish_ = false;
    int quiet_ = 0, skip_ = 0, patience_ = 5;  // en échantillons, sauf patience_
    float level_ = 0, noise_ = 60;
    std::vector<int16_t> said_, last_;
};
