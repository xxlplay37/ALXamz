#pragma once
// Langue de l'interface (version 3DS). Les textes sont écrits en français dans le code ; la traduction se fait au moment d'afficher.
// Les phrases dites à Alexa restent en français : c'est la langue dans laquelle elle répond.
#include <string>
namespace lang {
enum { FR, EN, ES, DE, IT, COUNT };
void set(int l);
int current();
std::string tr(const std::string& fr);     // texte d'origine s'il n'a pas de traduction ; utilisable depuis tous les threads
std::string lines(const std::string& fr);  // plusieurs lignes « nom : valeur »
std::string date(int weekday, int day, int month);              // « jeudi 24 décembre » ; weekday : 0 = dimanche ; month : 0 à 11
std::string shortDate(int weekday, int day, int month);         // « jeu. 24 déc. »
}
