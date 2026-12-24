#pragma once
// Dialogue direct avec Alexa (service vocal AVS, HTTP/2) : la 3DS reçoit elle-même la voix et le texte de la réponse.
#include "amazon.h"
#include "card.h"
#include <string>
#include <vector>

namespace avs {
struct Alert {
    std::string token, type, when, label = {};  // type : TIMER, ALARM, REMINDER ; when : date ISO donnée par Alexa
    long long dueMs = 0;            // échéance sur l'horloge platform::nowMs()
    long long totalMs = 0;          // durée au moment où le minuteur a été créé
};
struct Play {  // morceau à lire (AudioPlayer.Play)
    std::string url, token;
    long long offsetMs = 0;
    bool enqueue = false, replaceQueue = false;
};
struct Reply {
    std::string text;               // sous-titre ou carte, "" si Alexa n'en donne pas
    std::vector<std::string> mp3;   // voix d'Alexa, dans l'ordre
    std::vector<Play> plays;
    bool stopMusic = false, clearQueue = false;
    bool silent = false;            // demande traitée sans rien renvoyer (« stop »)
    bool alerts = false;            // un minuteur ou une alarme a été créé ou supprimé
    bool checkTimers = false;       // Amazon signale un changement dans les minuteurs du compte
    Card card;
    NowPlaying playing;
    bool understood = false;        // au moins une directive reçue
    bool expectSpeech = false;      // Alexa a posé une question et attend la suite
    std::string speech;             // jeton de la dernière phrase dite, à confirmer une fois lue
};
// Une des deux entrées : `text`, ou `pcm` (16 bits mono 16 kHz).
// `alerts` (minuteurs et alarmes) et `volume` (0 à 100) sont lus par Alexa et modifiés par ses réponses.
bool ask(Amazon& az, const std::string& text, const std::string& pcm, std::vector<Alert>& alerts, int& volume, Reply& out, std::string& err);
// Événement sans parole : état du lecteur, bouton suivant... `payload` : JSON. La réponse peut contenir un morceau.
bool event(Amazon& az, const std::string& ns, const std::string& name, const std::string& payload, std::vector<Alert>& alerts, int& volume, Reply& out, std::string& err);
// À appeler souvent entre deux demandes : reçoit ce qu'Alexa envoie d'elle-même. true si `out` contient quelque chose.
bool idle(Amazon& az, std::vector<Alert>& alerts, int& volume, Reply& out);
long long serverNow();  // heure d'Amazon en ms, 0 si inconnue
// État du lecteur, joint à chaque message. activity : IDLE, PLAYING, PAUSED, STOPPED, FINISHED.
void setPlayer(const std::string& token, long long offsetMs, const std::string& activity);
void shutdown();

// Exposé pour les tests.
std::string captionText(const std::string& vtt);
}
