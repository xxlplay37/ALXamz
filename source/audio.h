#pragma once
#include <string>
#include <vector>
// Lecture de la voix d'Alexa (MP3 en mémoire). NDSP si possible, sinon CSND (pas besoin de dspfirm.cdc).
namespace audio {
bool init();
void shutdown();
bool play(const std::vector<std::string>& mp3);  // remplace la lecture en cours
void setVolume(float v);  // 0 à 1
enum Sound { Sent, Alarm, Error };
void sound(Sound s);     // sans effet si Alexa parle
void stop();
bool playing();          // n'importe quel son
bool speaking();         // la voix d'Alexa
}
#include "player.h"
namespace audio {
void setMusicVolume(float v);  // 0 à 1, appliqué tout de suite
}
