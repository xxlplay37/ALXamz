#pragma once
// Fenêtre de la version PC : dessin, souris, saisie, options propres au PC. Positions en unités d'interface.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace window {
struct Edit {  // texte en cours de saisie ; la sélection va de anchor à caret
    std::string text;
    size_t caret = 0, anchor = 0;
    void set(const std::string& t) { text = t; caret = anchor = t.size(); }
};
bool open(bool hidden = false);
void show();                                    // ramène la fenêtre devant
bool hidden();                                  // réduite, ou en arrière-plan
bool focused();
void notify(const std::string& title, const std::string& text);  // notification de Windows
std::string takeDropped();                      // MP3 déposés dans la fenêtre, un par ligne
void close();
bool pump();                                    // lit clavier et souris ; false : fenêtre fermée
void present();
void setTopmost(bool on);
void toggleFullscreen();                        // F11
bool fullscreen();
void setTheme(bool dark, uint32_t caption);     // couleur de la barre de titre (Windows)
void edit(Edit* e, bool modal = false);         // où va le clavier ; nullptr : nulle part
bool takeEnter();                               // Entrée a été appuyée dans le champ
std::string ask(const std::string& hint, const std::string& initial, const std::string& ok);  // ui_pc.cpp
unsigned keysDown(); unsigned keysHeld();
void clearKeys();
void mouse(float& x, float& y);                 // hors de la fenêtre : valeurs négatives
bool takeRight();                               // clic droit
float takeWheel();
enum Cursor { Arrow, Hand, Beam };
void cursor(Cursor c);
void lively(bool on);                           // une animation est en cours : 60 images par seconde
void copy(const std::string& text);              // presse-papiers
void setZoom(float z);
int systemLanguage();                           // langue de Windows, numéros de lang.h
void openUrl(const std::string& url);
}
namespace pcapp {  // réglages ajoutés à la page Réglages
std::vector<std::pair<std::string, std::string>> rows();
void tap(int i);
void loadOptions();
void apply();
bool background();       // fermer la fenêtre laisse l'application en marche
std::string micName();  // "" : micro par défaut
}
