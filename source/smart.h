#pragma once
// Compléments à Alexa : comprendre une phrase de minuteur, et créer une fiche illustrée (Wikipédia, Open-Meteo)
// quand Amazon n'en envoie pas. Aucune dépendance à la 3DS (testé sur PC).
#include "card.h"
#include <string>
#include <vector>

namespace smart {
bool aboutTimer(const std::string& s);     // parle de minuteur, d'alarme ou de rappel
// Deux descriptions du même minuteur ? due : échéance ; total : durée ; age : temps depuis la création du premier (ms).
bool sameTimer(long long dueA, long long totalA, long long dueB, long long totalB, long long age);
bool cancelsTimer(const std::string& s);
int timerSeconds(const std::string& s);    // « minuteur de 5 minutes » -> 300 ; 0 si ce n'est pas une création
// Durée annoncée par Alexa quand elle lance un minuteur, même sans dire le mot : « 10 secondes, à partir de maintenant ».
// sure : false si la phrase n'est qu'une durée (« 10 minutes. »), qui peut répondre à une autre question.
int timerFromAnswer(const std::string& answer, bool& sure);
// Notes : comme les minuteurs, Alexa ne les envoie pas. On les retrouve dans la phrase, ou dans sa réponse.
bool wantsNote(const std::string& asked, std::string& text);   // « prends une note : acheter du pain » ; text vide s'il reste à le dire
std::string noteInAnswer(const std::string& answer);           // « J'ai noté : acheter du pain. » -> « Acheter du pain »
bool asksForNote(const std::string& answer);                   // « Que veux-tu noter ? »
bool showsNotes(const std::string& asked);                     // « montre mes notes »
bool aboutNotes(const std::string& s);                         // parle d'une note
// « supprime la note acheter du pain », « efface la deuxième note », « j'ai plus besoin de ma note »... which : notes visées dans `notes`
// (la plus récente en premier), vide si aucune ne correspond. recent : on vient de parler des notes, « supprime-la » suffit.
bool dropsNote(const std::string& asked, const std::vector<std::string>& notes, bool recent, std::vector<int>& which);
std::string tidyNote(const std::string& s);                    // majuscule au début, sans ponctuation finale
std::string reminderText(const std::string& asked);            // « rappelle-moi de sortir le pain dans 10 minutes » -> « Sortir le pain »
int alarmMinutes(const std::string& s);    // « réveil à 7 h 30 » -> 450 (minutes depuis minuit) ; -1 sinon
int durationIn(const std::string& s);                      // durée citée dans une phrase, en secondes
std::string pictureOf(const std::string& what);          // adresse d'une photo sur Wikipédia, "" si rien de sûr
std::string subject(const std::string& question);         // « qui est Victor Hugo » -> « victor hugo » ; "" si pas une question de culture
std::string subjectOfAnswer(const std::string& answer);   // « La tour Eiffel est une tour... » -> « la tour eiffel »
std::string cityOf(const std::string& question, const std::string& answer);
std::string skillName(const std::string& title);           // titre du magasin -> nom à dire : « Zen : sons relaxants » -> « Zen »
bool refused(const std::string& answer);                   // Alexa n'a pas trouvé ou pas compris
bool aboutWeather(const std::string& s);
// Télécharge de quoi remplir une fiche. false si rien de pertinent.
bool makeCard(const std::string& question, const std::string& answer, Card& out, const std::string& home = "");  // home : ville habituelle
bool forecast(const std::string& city, Forecast& out, std::string& err);
bool radios(const std::string& name, std::vector<RadioHit>& out, std::string& err);  // annuaire libre radio-browser.info
}
