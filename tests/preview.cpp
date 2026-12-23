// Aperçu de l'interface : FONTS=dossier/ preview sortie.png [image.jpg]
#include "../source/gfx.h"
#include "../source/images.h"
#include "../source/net.h"
#include "../source/ui.h"
#include <cstdio>
namespace net { Response send(const Request&) { return Response(); } }
namespace logx { void write(const char*, ...) {} }
namespace gfx { void shot(); void save(const char*); }
static void frames(View& v, int n) { while (n--) ui::draw(v); gfx::shot(); }
int main(int c, char** a)
{
    gfx::init();
    std::string jpg; char b[4096]; size_t n;
    if (c > 2) if (FILE* f = fopen(a[2], "rb")) { while ((n = fread(b, 1, sizeof b, f)) > 0) jpg.append(b, n); fclose(f); }
    Picture p; int big = 0, art = 0, mini = 0;
    if (images::decode(jpg, 150, 180, 14, p)) big = gfx::makeImage(p);
    if (images::decode(jpg, 150, 150, 14, p)) art = gfx::makeImage(p);
    if (images::decode(jpg, 44, 44, 10, p)) mini = gfx::makeImage(p);
    View v;
    v.clock = "18:24"; v.date = "mercredi 23 décembre"; v.status = "Prêt"; v.build = "2026-12-23"; v.linked = true;
    v.quick = {"Quelle heure est-il", "Quel temps fait-il", "Raconte une blague", "Stop", "Allume la lumière", "Éteins la lumière"};
    v.devices = {{"Cette 3DS", "Répond ici, avec la voix d'Alexa", true}, {"Echo Dot de la chambre", "En ligne", true}, {"Fire TV Salon", "Hors ligne", false}, {"iPhone", "En ligne, sans garantie de réponse", true}};
    v.radios = {"FIP", "France Inter", "franceinfo", "France Musique", "Mouv'", "NRJ"};
    frames(v, 1);
    ui::add(Bubble::Me, "Qui a construit la tour Eiffel ?");
    ui::add(Bubble::Alexa, "La tour Eiffel a été construite par l'entreprise de Gustave Eiffel, pour l'Exposition universelle de Paris de 1889.");
    ui::add(Bubble::Me, "Mets un minuteur de 5 minutes");
    v.recording = true; v.level = 0.3f; v.status = "Je t'écoute..."; frames(v, 30); v.recording = false; v.status = "Prêt";
    Card t; t.kind = Card::Text; t.title = "Tour Eiffel"; t.sub = "Wikipédia"; t.body = "La tour Eiffel est une tour de fer puddlé de 330 mètres de hauteur, située à Paris, à l'extrémité nord-ouest du parc du Champ-de-Mars. Construite par Gustave Eiffel et ses collaborateurs.";
    v.card = &t; v.pic[0] = big; v.speaking = true; ui::setPage(ui::Music); v.music = 2; v.song = "FIP"; v.artist = "Radio"; v.playing = 0; frames(v, 40); v.speaking = false;
    Card w; w.kind = Card::Weather; w.title = "Lyon"; w.sub = "mercredi 23 décembre"; w.now = "6°"; w.high = "9°"; w.low = "3°"; w.body = "Nuageux avec quelques averses";
    for (const char* d : {"Jeu", "Ven", "Sam", "Dim", "Lun"}) w.days.push_back({d, "9°", "3°", ""});
    v.card = &w; v.pic[0] = 0; ui::setPage(ui::Timers); v.alerts = {{"Minuteur", 287000, 300000}, {"Alarme", 5400000, 9000000}}; frames(v, 40);
    v.card = nullptr; v.pic[6] = art; v.pic[7] = mini; v.song = "One God Dub"; v.artist = "Kaya Project - Desert Phase"; v.posMs = 83000; v.lenMs = 245000; v.canSkip = true; ui::setPage(ui::Music); v.playing = -1; frames(v, 2600);
    v.music = 0; v.pic[6] = v.pic[7] = 0; ui::setPage(ui::SettingsPage); frames(v, 40);
    v.prefs.light = 1; v.prefs.accent = 1; ui::setPage(ui::Devices); v.alerts.clear(); frames(v, 40);
    ui::setPage(ui::Timers); ui::touch(v, true, true, 220, 20); ui::touch(v, false, false, 0, 0); v.chronoMs = 83400; v.chronoOn = true; v.music = 2; v.lenMs = 0; v.song = "FIP"; v.artist = "Radio"; frames(v, 40);
    v.linking = true; v.link = "http://192.168.1.23:8080"; v.prefs.light = 0; v.prefs.accent = 0; frames(v, 5); v.linking = false;
    Card l; l.kind = Card::List; l.title = "Liste de courses"; l.rows = {{"1.", "Lait"}, {"2.", "Œufs"}, {"3.", "Pâtes complètes et sauce tomate au basilic, deux bocaux"}, {"4.", "Pommes"}, {"5.", "Café"}, {"6.", "Pain"}}; v.card = &l; ui::setPage(ui::Home); frames(v, 40);
    gfx::save(a[1]);
}
