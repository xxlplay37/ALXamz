#pragma once
// Lecteur de musique : MP3 et AAC, fichiers, flux web, listes M3U/PLS et HLS. Un thread à lui.
#include <string>

namespace player {
enum State { Idle, Loading, Playing, Paused };
enum Origin { Alexa, Radio, File, Ambience };  // Ambience : adresse « synth:pluie », son fabriqué par la console
struct Track {
    std::string url, title, sub, token;  // token : identifiant donné par Alexa
    long long offsetMs = 0;
    Origin origin = Radio;
};
struct Event {
    enum Kind { None, Started, NearlyFinished, Finished, Failed, Skipped } kind = None;
    std::string token, message;
    long long offsetMs = 0;
    Origin origin = Radio;
};
struct Info {
    State state = Idle;
    Track track;
    std::string live;  // titre en cours annoncé par la radio
    long long posMs = 0, lenMs = 0;
    bool seekable = false;
    std::string tagTitle, tagArtist;  // étiquette ID3 trouvée dans le flux
};

bool init();
void shutdown();
void play(const Track& t);     // remplace tout
void enqueue(const Track& t);  // à la suite
void clearQueue();
void pause(bool on);
void stop();
void seek(long long ms);       // sans effet si info().seekable est faux
Info info();
bool poll(Event& e);
}

// Sortie du son : audio.cpp sur 3DS, un compteur dans les tests.
namespace sink {
int channels();  // voies de la sortie : 2, ou 6 sur PC avec de vraies enceintes 5.1
bool ready();                                           // false : pas de sortie possible
bool write(const short* pcm, int frames, int rate, int channels);  // false : plein, réessayer plus tard
int bufferedMs();
void pause(bool on);
void reset();                                           // coupe tout de suite
}
