#pragma once
// Réglages de l'interface, dans DATA_DIR/reglages.txt (une ligne « nom=valeur » par réglage).
#include <string>
struct Prefs {
    int wake = 1;       // écoute du mot « Alexa »
    int sens = 1;       // 0 faible, 1 normale, 2 forte
    int follow = 1;     // rouvre le micro quand Alexa pose une question
    int volume = 80;    // 0 à 100
    int sounds = 1;
    int light = 0;      // thème clair
    int accent = 0;
    int dim = 0;        // éteint les écrans au repos
    int cards = 1;      // fiches Wikipédia et météo quand Alexa n'en envoie pas
    int pick = 1;       // écran de choix du compte au démarrage : 0 jamais, 1 s'il y a plusieurs comptes, 2 toujours
    int account = 0;    // dernier compte utilisé
    int lang = 0;       // 0 : celle de la console, puis français, anglais, espagnol, allemand, italien
    int photos = 1;     // photos de la console à l'écran de repos
    void load();
    void save() const;
    float threshold() const { return sens == 0 ? 0.97f : sens == 1 ? 0.9f : 0.75f; }
};
