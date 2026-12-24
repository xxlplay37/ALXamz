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
    int glass = 60;     // effet verre : 0 opaque, 100 très translucide
    int backdrop = 0;   // fond : 0 aurore, 1 vif, 2 uni
    int voice = 0;      // animation de la voix : 0 halo, 1 orbe, 2 discrète
    int dim = 0;        // éteint les écrans au repos : 0 jamais, 1 après 45 s, 2 après 2 min, 3 après 5 min
    int output = 0;     // son de la 3DS : 0 stéréo, 1 surround, 2 mono
    int surround = 0;   // 5.1 virtuel du PC : 0 non, 1 léger, 2 moyen, 3 fort
    int speakers = 0;   // PC : 1 si de vraies enceintes 5.1 sont branchées
    int speech = 1;     // voix d'Alexa ; 0 : réponses écrites seulement
    int ring = 0;       // sonnerie des minuteurs, 0 à 3
    int music = 100;    // volume de la musique par rapport au reste, 10 à 100
    int big = 0;        // conversation en grands caractères (3DS)
    int depth = 1;      // relief de l'écran du haut (3DS)
    int cards = 1;      // fiches Wikipédia et météo quand Alexa n'en envoie pas
    int pick = 1;       // écran de choix du compte au démarrage : 0 jamais, 1 s'il y a plusieurs comptes, 2 toujours
    int account = 0;    // dernier compte utilisé
    int lang = 0;       // 0 : celle de la console, puis français, anglais, espagnol, allemand, italien
    int photos = 1;     // photos de la console à l'écran de repos
    void load();
    void save() const;
    float threshold() const { return sens == 0 ? 0.97f : sens == 1 ? 0.9f : 0.75f; }
};
