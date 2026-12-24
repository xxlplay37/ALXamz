#include "prefs.h"
#include "platform.h"
#include <cstdio>
#include <cstring>
#define PREFS_FILE DATA_DIR "/reglages.txt"

template <class P, class F>
static void each(P& p, F f)
{
    f("mot_magique", p.wake, 1);
    f("sensibilite", p.sens, 2);
    f("conversation", p.follow, 1);
    f("volume", p.volume, 100);
    f("sons", p.sounds, 1);
    f("theme_clair", p.light, 1);
    f("couleur", p.accent, 4);
    f("ecran_repos", p.dim, 1);
    f("fiches", p.cards, 1);
    f("photos", p.photos, 1);
    f("choix_compte", p.pick, 2);
    f("compte", p.account, 99);
    f("langue", p.lang, 5);
}
void Prefs::load()
{
    FILE* f = fopen(PREFS_FILE, "r");
    if (!f) return;
    char k[32];
    int v;
    while (fscanf(f, " %31[^=]=%d", k, &v) == 2)
        each(*this, [&](const char* n, int& x, int max) {
            if (!strcmp(n, k) && v >= 0 && v <= max) x = v;
        });
    fclose(f);
}
void Prefs::save() const
{
    FILE* f = fopen(PREFS_FILE, "w");
    if (!f) return;
    each(*this, [&](const char* n, const int& x, int) { fprintf(f, "%s=%d\n", n, x); });
    fclose(f);
}
