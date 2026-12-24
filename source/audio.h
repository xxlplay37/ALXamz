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
void setRing(int i);     // sonnerie choisie, 0 à 3
void setMode(int m);     // 3DS : 0 stéréo, 1 surround, 2 mono ; PC : force du 5.1 virtuel, 0 à 3
// Version PC : vraies enceintes 5.1
void setSpeakers(bool six);  // rouvre la sortie en 5.1 ou en stéréo
int speakers();              // nombre de voies réglé dans Windows ; 0 : inconnu
void testSpeakers();         // un son dans chaque enceinte, l'une après l'autre
int testing();               // enceinte en cours de test, 0 à 5 ; -1 : aucune
struct Tone { int f[4], ms[4]; };  // fréquences et durées ; une sonnerie finit par un silence, pour entendre « Alexa, stop »
inline const Tone& tone(Sound s, int ring)
{
    static const Tone T[] = {{{660, 880}, {70, 70}}, {{440, 330}, {110, 110}}},
                      RING[] = {{{880, 0, 880, 0}, {130, 80, 130, 1100}}, {{523, 659, 784, 0}, {200, 200, 380, 1200}}, {{1047, 784, 523, 0}, {240, 240, 460, 1200}}, {{1175, 0, 1175, 0}, {90, 50, 90, 750}}};
    return s == Alarm ? RING[ring & 3] : T[s == Error];
}
void stop();
bool playing();          // n'importe quel son
bool speaking();         // la voix d'Alexa
}
#include "player.h"
namespace audio {
void setMusicVolume(float v);  // 0 à 1, appliqué tout de suite
}
