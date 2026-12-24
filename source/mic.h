#pragma once
// Micro de la 3DS : un thread lit le son en continu et le donne à Ear.
#include "ear.h"
namespace mic {
bool init();
void shutdown();
void configure(bool wake, float threshold);
void mute(bool on);              // ignore le mot magique (Alexa parle, page de liaison...)
bool begin(bool preroll, int patience = 5);
void finish();
void cancel();
Ear::Event poll();               // dernier événement, une seule fois
bool recording();
float level();
std::string take();
}
