#include "smart.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include "util.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <jansson.h>
#include <vector>

namespace smart {
typedef std::vector<std::string> Words;

static bool has(const std::string& s, std::initializer_list<const char*> list)
{
    for (const char* k : list)
        if (s.find(k) != std::string::npos) return true;
    return false;
}
// Minuscules, accents gardés ; ponctuation, apostrophes et tirets remplacés par des espaces.
static Words words(const std::string& in)
{
    std::string s = normalizeCommand(in), w;
    Words out;
    for (size_t i = 0; i <= s.size(); i++) {
        bool sep = i == s.size() || strchr(" ,.!?;:'\"-()", s[i]);
        if (!sep && s.compare(i, 3, "’") == 0) {
            sep = true;
            i += 2;
        }
        if (!sep) {
            // « 1h30 », « 5min » : on sépare chiffres et lettres
            if (!w.empty() && (isdigit((unsigned char)s[i]) != 0) != (isdigit((unsigned char)w.back()) != 0)) {
                out.push_back(w);
                w.clear();
            }
            w += s[i];
        } else if (!w.empty()) {
            out.push_back(w);
            w.clear();
        }
    }
    return out;
}

// Nombre à partir de w[i], en chiffres ou en lettres. Avance i. -1 si ce n'est pas un nombre.
static int number(const Words& w, size_t& i)
{
    static const struct { const char* n; int v; } N[] = {
        {"un", 1}, {"une", 1}, {"deux", 2}, {"trois", 3}, {"quatre", 4}, {"cinq", 5}, {"six", 6}, {"sept", 7}, {"huit", 8}, {"neuf", 9}, {"dix", 10},
        {"onze", 11}, {"douze", 12}, {"treize", 13}, {"quatorze", 14}, {"quinze", 15}, {"seize", 16}, {"vingt", 20}, {"trente", 30},
        {"quarante", 40}, {"cinquante", 50}, {"soixante", 60}};
    if (i < w.size() && isdigit((unsigned char)w[i][0])) return atoi(w[i++].c_str());
    int total = -1;
    while (i < w.size()) {
        size_t k = i;
        if (total >= 20 && w[k] == "et" && k + 1 < w.size() && (w[k + 1] == "un" || w[k + 1] == "une")) k++;
        int v = -1;
        for (auto& n : N)
            if (w[k] == n.n) v = n.v;
        if (v < 0 || (total >= 0 && (v >= 20 || (total % 10 && total != 10)))) break;
        total = total < 0 ? v : total + v;
        i = k + 1;
    }
    return total;
}

bool aboutTimer(const std::string& s)
{
    return has(normalizeCommand(s), {"minuteur", "minuterie", "timer", "compte à rebours", "alarme", "réveil", "rappel"});
}
std::string skillName(const std::string& title)
{
    size_t e = title.size();
    for (const char* k : {" - ", " – ", " — ", ":", "(", "|", "[", "!", ", ", "®", "™"}) {
        const size_t p = title.find(k);
        if (p != std::string::npos && p >= 2) e = std::min(e, p);
    }
    const std::string s = trim(title.substr(0, e));
    return s.size() < 2 ? trim(title) : s;
}
bool refused(const std::string& a)
{
    return has(normalizeCommand(a), {"trouve pas", "trouvé", "ne sais pas", "désolé", "pas compris", "ne connais pas", "pas en mesure", "ne peux pas", "n'est pas activée", "pas prise en charge", "pas disponible", "un problème"});
}
bool sameTimer(long long dueA, long long totalA, long long dueB, long long totalB, long long age)
{
    return std::llabs(dueA - dueB) < 10000 || (std::llabs(totalA - totalB) < 3000 && age < 120000);
}
bool cancelsTimer(const std::string& s)
{
    return aboutTimer(s) && has(normalizeCommand(s), {"annul", "supprim", "arrêt", "enlèv", "coupe", "stop"});
}

static const std::initializer_list<const char*> TIMER = {"minuteur", "minuterie", "timer", "compte à rebours"};
static const std::initializer_list<const char*> NOT_NEW = {"reste", "restant", "aucun", "pas de", "terminé", "combien", "annul", "supprim", "arrêt", "il y a", "déjà"};

static int duration(const Words& w)
{
    long long total = 0;
    int last = 0;  // dernière unité, pour « 1 heure 30 » et « et demie »
    for (size_t i = 0; i < w.size();) {
        if (w[i] == "demi" && i + 1 < w.size() && w[i + 1].compare(0, 5, "heure") == 0) {
            total += 1800;
            i += 2;
            continue;
        }
        if ((w[i] == "demie" || w[i] == "demi") && last) {
            total += last / 2;
            i++;
            continue;
        }
        if (w[i] == "quart" && i + 2 < w.size() && w[i + 2].compare(0, 5, "heure") == 0) {
            total += 900;
            i += 3;
            continue;
        }
        size_t at = i;
        int n = number(w, i);
        if (n < 0) {
            i = at + 1;
            continue;
        }
        const std::string u = i < w.size() ? w[i] : "";
        int unit = u == "h" || u.compare(0, 5, "heure") == 0 ? 3600 : u == "min" || u == "mn" || u.compare(0, 6, "minute") == 0 ? (u.compare(0, 8, "minuteur") ? 60 : 0) : u == "s" || u == "sec" || u.compare(0, 7, "seconde") == 0 ? 1 : 0;
        if (u.compare(0, 5, "quart") == 0 && i + 2 < w.size() && w[i + 2].compare(0, 5, "heure") == 0) {  // trois quarts d'heure
            total += 900LL * n;
            i += 3;
        } else if (unit) {
            total += (long long)n * unit;
            last = unit;
            i++;
        } else if (last == 3600 && n < 60) {
            total += n * 60;
            last = 0;
        } else if (last == 60 && n < 60) {
            total += n;
            last = 0;
        }
    }
    return total > 0 && total <= 24 * 3600 ? (int)total : 0;
}

int timerSeconds(const std::string& in)
{
    std::string s = normalizeCommand(in);
    return has(s, TIMER) && !cancelsTimer(s) && !has(s, NOT_NEW) ? duration(words(s)) : 0;
}

std::string tidyNote(const std::string& in)
{
    std::string s = trim(in);
    while (!s.empty() && strchr(" .,;:\"'", s[0])) s.erase(0, 1);
    while (!s.empty() && strchr(" .,;:\"", s.back())) s.pop_back();
    for (const char* q : {"«", "»", "“", "”"}) {
        for (size_t p; (p = s.find(q)) != std::string::npos;) s.erase(p, strlen(q));
        s = trim(s);
    }
    while (s.compare(0, 2, "\xC2\xA0") == 0) s.erase(0, 2);
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] -= 32;
    else if (s.size() > 1 && (unsigned char)s[0] == 0xC3 && (unsigned char)s[1] >= 0xA0 && (unsigned char)s[1] != 0xB7) s[1] -= 0x20;  // é -> É
    return s.size() > 300 ? s.substr(0, s.rfind(' ', 300)) : s;
}
bool wantsNote(const std::string& asked, std::string& text)
{
    std::string s = normalizeCommand(asked);
    text.clear();
    for (const char* p : {"s'il te plaît ", "s'il te plait ", "est-ce que tu peux ", "tu peux ", "peux-tu ", "je veux ", "je voudrais "})
        if (s.compare(0, strlen(p), p) == 0) s = s.substr(strlen(p));
    static const char* START[] = {"prends une note", "prend une note", "prends en note", "prend en note", "prends note", "prend note", "prendre une note", "ajoute une note", "ajouter une note", "crée une note", "créer une note", "créé une note", "fais une note", "écris une note",
        "écrire une note", "mets une note", "enregistre une note", "sauvegarde une note", "nouvelle note", "note que ", "note de ", "note d'", "note : ", "note: ", "note, ", "ajoute à mes notes", "ajoute dans mes notes", "écris dans mes notes", "note dans mes notes"};
    size_t n = 0;
    for (const char* p : START)
        if (s.compare(0, strlen(p), p) == 0) n = std::max(n, strlen(p));
    if (!n) {  // « ajoute acheter du pain à mes notes »
        for (const char* p : {"ajoute ", "note ", "mets ", "écris "})
            for (const char* e : {" à mes notes", " dans mes notes", " en note", " aux notes"}) {
                const size_t a = strlen(p), b = strlen(e);
                if (s.size() > a + b && s.compare(0, a, p) == 0 && s.compare(s.size() - b, b, e) == 0) {
                    text = tidyNote(s.substr(a, s.size() - a - b));
                    return true;
                }
            }
        return false;
    }
    if (n < s.size() && n > 0 && s[n - 1] != ' ' && s[n - 1] != '\'' && isalpha((unsigned char)s[n])) return false;  // « nouvelle notebook »
    s = trim(s.substr(n));
    for (bool again = true; again;) {
        again = false;
        for (const char* p : {":", ",", "que je dois ", "je dois ", "qui dit ", "qui s'appelle ", "disant ", "pour dire ", "avec ", "de penser à ", "que ", "qu'", "pour ", "de ", "d'"})
            if (s.compare(0, strlen(p), p) == 0) {
                s = trim(s.substr(strlen(p)));
                again = true;
                break;
            }
    }
    text = tidyNote(s);
    return true;
}
std::string noteInAnswer(const std::string& a)
{
    const std::string s = normalizeCommand(a);
    if (s.find("note") == std::string::npos && s.find("noté") == std::string::npos) return "";
    for (const char* p : {"j'ai noté", "c'est noté", "note ajoutée", "note créée", "note enregistrée", "j'ai créé la note", "j'ai ajouté la note", "j'ai enregistré la note", "voici ta note", "voici votre note", "noté"}) {
        const size_t at = s.find(p);
        if (at == std::string::npos) continue;
        std::string x = trim(s.substr(at + strlen(p)));
        if (x.empty() || (x[0] != ':' && x[0] != ',' && x.compare(0, 2, "«") != 0 && x[0] != '"')) continue;
        x = tidyNote(x.substr(0, x.find(". ")));
        if (x.size() > 1) return x;
    }
    return "";
}
bool asksForNote(const std::string& a)
{
    const std::string s = normalizeCommand(a);
    return a.find('?') != std::string::npos && has(s, {"note"}) && has(s, {"que ", "quel", "quoi", "contenu", "dois-je", "veux", "voulez", "souhait"});
}
bool showsNotes(const std::string& q) { const std::string s = normalizeCommand(q); return has(s, {"mes notes"}) && has(s, {"montre", "lis", "affiche", "ouvre", "voir", "quelles"}); }
// Mots sans accents, pour comparer des phrases dites ou tapées vite.
static Words plain(const std::string& in)
{
    Words w = words(in);
    for (auto& x : w) {
        std::string o;
        for (size_t i = 0; i < x.size(); i++) {
            const unsigned char c = x[i], d = i + 1 < x.size() ? x[i + 1] : 0;
            if (c == 0xC5 && d == 0x93) o += "oe";
            else if (c == 0xC3 && d >= 0xA0) o += d <= 0xA5 ? 'a' : d == 0xA7 ? 'c' : d >= 0xA8 && d <= 0xAB ? 'e' : d >= 0xAC && d <= 0xAF ? 'i' : d >= 0xB2 && d <= 0xB6 ? 'o' : d >= 0xB9 && d <= 0xBC ? 'u' : '?';
            else {
                o += (char)c;
                continue;
            }
            i++;
        }
        x = o;
    }
    return w;
}
static bool among(const std::string& w, std::initializer_list<const char*> l)
{
    for (auto k : l)
        if (w == k) return true;
    return false;
}
static bool isNote(const std::string& w) { return among(w, {"note", "notes", "not", "nots", "memo", "memos"}); }
static bool isDrop(const std::string& w)
{
    for (auto k : {"suppr", "supr", "effac", "efac", "enlev", "retir", "annul", "oubli", "elimin", "detrui", "degag"})
        if (w.compare(0, strlen(k), k) == 0 && w != "suppression") return true;
    return among(w, {"jette", "jeter", "jete", "vire", "virer", "raye", "rayer", "barre", "barrer", "ote", "oter", "vide", "vider", "coche", "cocher", "delete"});
}
// Place dans la liste (la plus récente en premier) : 0, 1, 2... ; -2 : la plus ancienne ; -1 : ce n'est pas un rang.
static int rankOf(const std::string& w)
{
    static const char* R[] = {"premiere", "deuxieme", "troisieme", "quatrieme", "cinquieme", "sixieme", "septieme", "huitieme", "neuvieme", "dixieme"};
    for (int i = 0; i < 10; i++)
        if (w == R[i]) return i;
    return among(w, {"derniere", "recente"}) ? 0 : w == "seconde" ? 1 : among(w, {"ancienne", "vieille"}) ? -2 : -1;
}
static bool alike(const std::string& a, const std::string& b)  // « achète » et « acheter », « pain » et « pains »
{
    if (a == b) return true;
    size_t n = 0;
    while (n < a.size() && n < b.size() && a[n] == b[n]) n++;
    return n >= 4 && n + 2 >= std::max(a.size(), b.size());
}
bool aboutNotes(const std::string& s)
{
    for (auto& w : plain(s))
        if (isNote(w)) return true;
    return false;
}
bool dropsNote(const std::string& asked, const std::vector<std::string>& notes, bool recent, std::vector<int>& which)
{
    which.clear();
    const Words w = plain(asked);
    size_t verb = w.size(), note = w.size();
    for (size_t i = w.size(); i-- > 0;)
        if (isNote(w[i])) note = i;
    for (size_t i = 0; i < w.size() && verb == w.size(); i++)
        if (isDrop(w[i]) || (w[i] == "besoin" && i && w[i - 1] == "plus")) verb = i;
    if (verb == w.size()) return false;
    const bool named = note < w.size();
    if (w[verb] != "besoin") {
        if (verb + 1 < w.size() && among(w[verb + 1], {"pas", "jamais"})) return false;  // « n'oublie pas ma note »
        // Avant le verbe : une formule de politesse, ou la note elle-même (« ma note pain, supprime-la »).
        bool polite = true;
        size_t lead = 0;
        while (lead < verb && among(w[lead], {"la", "ma", "mes", "les", "cette", "dans", "de"})) lead++;
        for (size_t i = 0; i < verb; i++) {
            if (among(w[i], {"ne", "n"})) return false;
            polite = polite && among(w[i], {"s", "il", "te", "vous", "plait", "stp", "est", "ce", "que", "tu", "peux", "pouvez", "pourrais", "je", "veux", "voudrais", "j", "aimerais", "la", "le", "les", "ok", "maintenant", "et", "alors", "bon", "bien", "non", "faut", "me", "m", "moi"});
        }
        if (!polite && !(lead < verb && isNote(w[lead]))) return false;
    }
    // Ce qui désigne la note : tout le reste, sans les petits mots.
    Words what;
    bool all = false, pronoun = false, several = false;
    for (size_t i = 0; i < w.size(); i++) {
        if (among(w[i], {"sauf", "excepte"})) return named;  // trop risqué : la page s'ouvre, rien n'est effacé
        if (among(w[i], {"oeil", "coup"})) return false;     // « jette un œil à mes notes »
        if (i == verb) continue;
        if (w[i] == "tout" && i + 2 < w.size() && w[i + 1] == "de" && w[i + 2] == "suite") {
            i += 2;
            continue;
        }
        if (among(w[i], {"toutes", "tous", "tout", "toute"}) && (!named || i < note)) {
            all = true;
            continue;
        }
        if (isNote(w[i])) {
            several = several || (i == note && among(w[i], {"notes", "nots", "memos"}));
            continue;
        }
        if (i > verb && among(w[i], {"la", "le", "ca", "cela", "celle"})) pronoun = true;
        if (among(w[i], {"la", "le", "les", "l", "ma", "mes", "mon", "ta", "tes", "cette", "ce", "ces", "ca", "cela", "celle", "ci", "un", "une", "de", "du", "des", "d", "sur", "pour", "avec", "qui", "que", "qu", "dit", "disait", "parle",
                "appelle", "appelee", "intitulee", "concernant", "s", "il", "te", "vous", "plait", "stp", "merci", "dans", "a", "au", "aux", "en", "et", "est", "j", "ai", "je", "n", "ne", "plus", "besoin", "tu", "peux", "pouvez", "pourrais",
                "veux", "voudrais", "aimerais", "me", "m", "moi", "numero", "enregistree", "maintenant", "alexa", "ok", "alors", "bon", "bien", "non", "faut", "c", "y"}))
            continue;
        what.push_back(w[i]);
    }
    const int n = (int)notes.size();
    if (!named) {
        // Sans le mot « note » : seulement juste après en avoir parlé, ou si la phrase reprend exactement une note.
        for (auto& x : w)
            if (among(x, {"liste", "listes", "courses", "minuteur", "minuteurs", "minuterie", "timer", "alarme", "alarmes", "reveil", "rappel", "rappels", "playlist", "skill"})) return false;
        if (all) return false;
        if (what.empty()) {
            if (!recent || !pronoun || !n) return false;
            which = {0};
            return true;
        }
    }
    // « la deuxième note », « la note 2 », « les deux dernières notes »
    if (named || recent) {
        int rank = -1, count = 0;
        bool only = !what.empty();
        for (size_t i = 0; i < what.size();) {
            size_t k = i;
            const int r = rankOf(what[i]), v = r == -1 ? number(what, k) : -1;
            if (r != -1) {
                rank = what[i] == "derniere" && i && what[i - 1] == "avant" ? 1 : r;
                i++;
            } else if (v > 0) {
                count = v;
                i = k;
            } else if (among(what[i], {"avant", "dernieres", "premieres", "recentes"})) i++;
            else {
                only = false;
                break;
            }
        }
        if (only) {
            if (rank == -1 && !count) rank = 0;
            if (count && several && rank == -1) {
                for (int i = 0; i < count && i < n; i++) which.push_back(i);
            } else {
                const int at = rank == -2 ? n - 1 : rank >= 0 ? rank : count - 1;
                if (at >= 0 && at < n) which.push_back(at);
            }
            return named || !which.empty();
        }
    }
    if (what.empty()) {  // « supprime la note » : la dernière enregistrée ; « supprime mes notes » : toutes
        for (int i = 0; i < n && (i == 0 || all || several); i++) which.push_back(i);
        return true;
    }
    while (!what.empty() && rankOf(what[0]) != -1) what.erase(what.begin());  // « la dernière note sur le pain »
    size_t best = 0;
    for (int i = 0; i < n; i++) {
        const Words x = plain(notes[i]);
        size_t hits = 0;
        for (auto& k : what)
            for (auto& y : x)
                if (alike(k, y)) {
                    hits++;
                    break;
                }
        if (!named) {  // la phrase entière doit être la note
            Words rest(w.begin() + verb + 1, w.end());
            if (rest == x) {
                which = {i};
                return true;
            }
        } else if (all) {
            if (hits == what.size()) which.push_back(i);
        } else if (hits * 2 > what.size() && hits > best) {
            best = hits;
            which = {i};
        }
    }
    return named;
}
std::string reminderText(const std::string& q)
{
    const std::string s = normalizeCommand(q);
    size_t p = std::string::npos;
    for (const char* k : {"rappelle-moi ", "rappelle moi ", "rappel pour ", "rappel de ", "rappel d'", "rappelez-moi "}) {
        const size_t at = s.find(k);
        if (at != std::string::npos && p == std::string::npos) p = at + strlen(k);
    }
    if (p == std::string::npos) return "";
    std::string x = trim(s.substr(p));
    // La date peut venir avant (« dans 10 minutes de sortir le pain ») ou après.
    if (has(x.substr(0, 5), {"dans ", "à ", "demai"})) {
        const size_t d = std::min(x.find(" de "), std::min(x.find(" d'"), x.find(" que ")));
        if (d == std::string::npos) return "";
        x = trim(x.substr(d));
    }
    for (const char* k : {"de ", "d'", "que ", "qu'", "pour "})
        if (x.compare(0, strlen(k), k) == 0) {
            x = x.substr(strlen(k));
            break;
        }
    for (size_t at = x.find(" dans "); at != std::string::npos; at = x.find(" dans ", at + 1))
    {
        const Words w = words(x.substr(at + 6));
        size_t i = 0;
        if (duration(w) > 0 && number(w, i) >= 0) {  // « dans le four » reste, « dans 10 minutes » part
            x = x.substr(0, at);
            break;
        }
    }
    for (size_t at = x.find(" à "); at != std::string::npos; at = x.find(" à ", at + 1)) {
        const Words w = words(x.substr(at + 4));
        size_t i = 0;
        if (!w.empty() && (number(w, i) >= 0 || w[0] == "midi" || w[0] == "minuit")) {
            x = x.substr(0, at);
            break;
        }
    }
    for (const char* k : {" demain", " ce soir", " ce matin", " cet après-midi"}) x = x.substr(0, x.find(k));
    x = tidyNote(x);
    return x.size() > 80 ? "" : x;
}
int timerFromAnswer(const std::string& in, bool& sure)
{
    std::string s = normalizeCommand(in);
    sure = has(s, TIMER) || has(s, {"à partir de maintenant", "c'est parti", "commence maintenant", "commencent maintenant", "top chrono", "je lance", "décompte"});
    if (has(s, NOT_NEW) || s.size() > 160) return 0;
    Words w = words(s);
    int sec = duration(w);
    if (!sec || sure) return sec;
    // Sans mot-clé, la phrase doit commencer par la durée, après une éventuelle formule de politesse.
    size_t i = 0;
    while (i < w.size() && has(" " + w[i] + " ", {" d ", " accord ", " ok ", " très ", " bien ", " entendu ", " parfait ", " voilà ", " sûr ", " et ", " c ", " est ", " noté ", " fait "})) i++;
    bool half = i < w.size() && (w[i] == "une" || w[i] == "un");
    return s.size() <= 80 && (number(w, i) > 0 || half) ? sec : 0;
}

int alarmMinutes(const std::string& in)
{
    std::string s = normalizeCommand(in);
    if (!has(s, {"alarme", "réveil"}) || cancelsTimer(s) || has(s, {"aucun", "pas de"})) return -1;
    Words w = words(s);
    for (size_t i = 0; i < w.size(); i++) {
        if (w[i] == "midi") return 720;
        if (w[i] == "minuit") return 0;
        size_t k = i;
        int h = number(w, k), m = 0;
        if (h < 0 || h > 23 || k >= w.size() || (w[k] != "h" && w[k].compare(0, 5, "heure"))) continue;
        k++;
        if (k + 1 < w.size() && w[k] == "et" && w[k + 1].compare(0, 4, "demi") == 0) m = 30;
        else {
            size_t q = k;
            int x = number(w, q);
            if (x >= 0 && x < 60) m = x;
        }
        if (has(s, {"du soir", "de l'après"}) && h < 12) h += 12;
        return h * 60 + m;
    }
    return -1;
}

bool aboutWeather(const std::string& s) { return has(normalizeCommand(s), {"temps fait", "temps va", "temps qu", "météo", "température", "pleuvoir", "pluie", "neiger", "averses", "degrés"}); }

static std::string dropArticle(std::string s)
{
    for (const char* a : {"un ", "une ", "le ", "la ", "les ", "l'", "des ", "du ", "de la ", "de l'", "de ", "d'"})
        if (s.compare(0, strlen(a), a) == 0) return s.substr(strlen(a));
    return s;
}

std::string subject(const std::string& q)
{
    std::string s = normalizeCommand(q);
    static const char* P[] = {
        "qui est ", "qui était ", "qui sont ", "qui étaient ", "c'est qui ", "c'est quoi ", "qu'est-ce que c'est que ", "qu'est-ce que c'est ", "qu'est-ce qu'", "qu'est-ce que ",
        "où se trouve ", "où se trouvent ", "où est ", "où sont ", "parle-moi de ", "parle moi de ", "parle-moi d'", "parle-moi du ", "parle-moi des ", "montre-moi ", "montre moi ", "montre ",
        "quel âge a ", "quelle est la hauteur de ", "quelle est la taille de ", "quelle est la capitale de ", "quelle est la population de ", "combien mesure ", "quand est né ", "quand est née ", "quand est mort ", "quand est morte ",
        "qui a construit ", "qui a inventé ", "qui a écrit ", "qui a peint ", "qui a découvert ", "définition de ", "raconte-moi l'histoire de ", "raconte-moi l'histoire du ", "l'histoire de ", "recherche ", "cherche ", "wikipédia "};
    for (const char* p : P) {
        size_t n = strlen(p);
        if (s.compare(0, n, p) != 0) continue;
        std::string x = s.substr(n);
        for (const char* i : {"une image de ", "une image d'", "une image du ", "une photo de ", "une photo d'", "une photo du ", "des images de ", "des photos de "})
            if (x.compare(0, strlen(i), i) == 0) x = x.substr(strlen(i));
        x = trim(dropArticle(x));
        // Questions sur l'instant ou la maison : pas de fiche.
        if (x.size() < 3 || has(x, {"mon ", "ma ", "mes ", "il ", "tu ", "je ", "on ", "ça", "allumé", "téléphone"})) return "";
        return x;
    }
    return "";
}

std::string subjectOfAnswer(const std::string& a)
{
    if (a.size() < 40) return "";
    std::string s = a;
    for (const char* p : {"Selon ", "D'après ", "Voici "}) {
        size_t c = s.find(", ");
        if (s.compare(0, strlen(p), p) == 0 && c != std::string::npos && c < 40) s = s.substr(c + 2);
    }
    size_t e = std::string::npos;
    for (const char* v : {" est ", " était ", " sont ", " étaient ", " a été ", " fut ", " mesure ", " désigne ", ", né ", ", née ", " ("}) e = std::min(e, s.find(v));
    if (e == std::string::npos || e < 3 || e > 45) return "";
    std::string x = trim(dropArticle(normalizeCommand(s.substr(0, e))));
    Words w = words(x);
    if (x.size() < 3 || w.empty() || w.size() > 5) return "";
    for (const char* no : {"il", "elle", "ce", "c", "cela", "ça", "je", "tu", "on", "votre", "ton", "ta", "vos", "tes", "heure", "minuteur", "alarme", "lumière", "volume", "liste", "désolé", "aujourd", "demain", "nous", "température"})
        for (auto& k : w)
            if (k == no) return "";
    return x;
}

std::string cityOf(const std::string& q, const std::string& a)
{
    // Dans la réponse, une ville commence par une majuscule : « À Lyon, il fait... »
    for (const char* p : {"À ", "à ", "pour ", "Pour ", "sur "})
        for (size_t at = a.find(p); at != std::string::npos; at = a.find(p, at + 1)) {
            if (at > 0 && a[at - 1] != ' ' && a[at - 1] != '\n') continue;
            std::string city;
            size_t i = at + strlen(p);
            while (i < a.size()) {
                size_t e = a.find_first_of(" ,.;:!?\n", i);
                if (e == std::string::npos) e = a.size();
                std::string w = a.substr(i, e - i);
                bool cap = !w.empty() && ((w[0] >= 'A' && w[0] <= 'Z') || ((unsigned char)w[0] == 0xC3 && w.size() > 1 && (unsigned char)w[1] < 0xA0));
                if (!cap) break;
                city += (city.empty() ? "" : " ") + w;
                i = e + 1;
                if (e >= a.size() || a[e] != ' ') break;
            }
            if (city.size() > 1) return city;
        }
    std::string s = " " + normalizeCommand(q) + " ";
    size_t p = s.find(" à ");
    if (p == std::string::npos) return "";
    s = s.substr(p + 4);
    for (const char* stop : {" demain", " aujourd", " ce ", " cette ", " pour ", " dans ", " en ", " lundi", " mardi", " mercredi", " jeudi", " vendredi", " samedi", " dimanche"}) s = s.substr(0, s.find(stop));
    return trim(s);
}

// ---------------------------------------------------------------- Fiches
static json_t* get(const std::string& url)
{
    net::Request q;
    q.url = url;
    q.media = true;
    q.timeoutS = 12;
    q.headers = {"User-Agent: ALXamz/1.0 (Nintendo 3DS homebrew)", "Accept: application/json"};
    net::Response r = net::send(q);
    return r.ok() ? json_loadb(r.body.data(), r.body.size(), 0, nullptr) : nullptr;
}
static std::string str(const json_t* o, const char* k)
{
    const char* s = json_string_value(json_object_get(o, k));
    return s ? s : "";
}

static bool wikipedia(const std::string& what, const std::string& context, Card& c)
{
    json_t* j = get("https://fr.wikipedia.org/w/api.php?action=query&format=json&formatversion=2&generator=search&gsrlimit=1&prop=pageimages%7Cextracts%7Cdescription"
                    "&piprop=thumbnail&pithumbsize=" THUMB "&pilicense=any&exintro=1&explaintext=1&exsentences=3&gsrsearch=" + urlEncode(what));
    json_t* p = json_array_get(json_object_get(json_object_get(j, "query"), "pages"), 0);
    c = Card();
    c.title = str(p, "title");
    c.body = str(p, "extract");
    c.image = str(json_object_get(p, "thumbnail"), "source");
    for (size_t a; (a = c.body.find(" [")) != std::string::npos;) {  // prononciation en alphabet phonétique
        size_t b = c.body.find(']', a);
        if (b == std::string::npos) break;
        c.body.erase(a, b - a + 1);
    }
    json_decref(j);
    // Le titre trouvé doit vraiment parler de la question : sinon, pas de fiche plutôt qu'une fiche fausse.
    std::string all = " " + normalizeCommand(what + " " + context) + " ";
    bool related = false;
    for (auto& w : words(c.title)) related = related || (w.size() >= 3 && all.find(w) != std::string::npos);
    if (c.title.empty() || c.body.empty() || !related) return false;
    c.kind = Card::Text;
    c.sub = "Wikipédia, CC BY-SA";
    return true;
}

static int sky(int code, const char*& label)
{
    if (code == 0) { label = "Ciel dégagé"; return 0xe430; }
    if (code <= 2) { label = "Quelques nuages"; return 0xe430; }
    if (code == 3) { label = "Couvert"; return 0xe2bd; }
    if (code <= 48) { label = "Brouillard"; return 0xe3a5; }
    if (code <= 57) { label = "Bruine"; return 0xe798; }
    if (code <= 67) { label = "Pluie"; return 0xe798; }
    if (code <= 77) { label = "Neige"; return 0xeb3b; }
    if (code <= 82) { label = "Averses"; return 0xe798; }
    if (code <= 86) { label = "Averses de neige"; return 0xeb3b; }
    label = "Orage";
    return 0xebdb;
}

static bool weather(const std::string& city, Card& c)
{
    json_t* g = get("https://geocoding-api.open-meteo.com/v1/search?count=1&language=fr&format=json&name=" + urlEncode(city));
    json_t* r = json_array_get(json_object_get(g, "results"), 0);
    double lat = json_number_value(json_object_get(r, "latitude")), lon = json_number_value(json_object_get(r, "longitude"));
    c = Card();
    c.title = str(r, "name");
    std::string country = str(r, "country");
    json_decref(g);
    if (c.title.empty()) return false;
    char q[256];
    snprintf(q, sizeof(q), "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,weather_code"
             "&daily=weather_code,temperature_2m_max,temperature_2m_min&timezone=auto&forecast_days=6", lat, lon);
    json_t* f = get(q);
    json_t *now = json_object_get(f, "current"), *d = json_object_get(f, "daily"), *t = json_object_get(d, "time");
    auto deg = [&](const char* k, size_t i) { return std::to_string((int)std::lround(json_number_value(json_array_get(json_object_get(d, k), i)))) + "°"; };
    bool ok = json_is_object(now) && json_array_size(t) > 1;
    if (ok) {
        const char* label = "";
        c.kind = Card::Weather;
        c.icon = sky((int)json_number_value(json_object_get(now, "weather_code")), label);
        c.body = label;
        c.now = std::to_string((int)std::lround(json_number_value(json_object_get(now, "temperature_2m")))) + "°";
        c.high = deg("temperature_2m_max", 0);
        c.low = deg("temperature_2m_min", 0);
        c.sub = country + (country.empty() ? "" : " - ") + "Open-Meteo.com";
        static const char* D[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
        for (size_t i = 1; i < json_array_size(t) && i < 6; i++) {
            Card::Day x;
            long long ms = isoToMs(std::string(json_string_value(json_array_get(t, i)) ? json_string_value(json_array_get(t, i)) : "") + "T00:00:00Z");
            x.name = D[(ms / 86400000 + 4) % 7];
            x.high = deg("temperature_2m_max", i);
            x.low = deg("temperature_2m_min", i);
            x.icon = sky((int)json_number_value(json_array_get(json_object_get(d, "weather_code"), i)), label);
            c.days.push_back(x);
        }
    }
    json_decref(f);
    return ok;
}

bool forecast(const std::string& city, Forecast& o, std::string& err)
{
    err = "Météo inaccessible. Vérifie la connexion.";
    json_t* g = get("https://geocoding-api.open-meteo.com/v1/search?count=1&language=fr&format=json&name=" + urlEncode(city));
    if (!g) return false;
    json_t* p = json_array_get(json_object_get(g, "results"), 0);
    const double lat = json_number_value(json_object_get(p, "latitude")), lon = json_number_value(json_object_get(p, "longitude"));
    o = Forecast();
    o.city = str(p, "name");
    o.country = str(p, "admin1").empty() ? str(p, "country") : str(p, "admin1");
    json_decref(g);
    if (o.city.empty()) {
        err = "Ville introuvable : " + city + ".";
        return false;
    }
    char q[512];
    snprintf(q, sizeof(q), "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,weather_code"
             "&hourly=temperature_2m,weather_code,precipitation_probability&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset&timezone=auto&forecast_days=7", lat, lon);
    json_t* f = get(q);
    json_t *c = json_object_get(f, "current"), *h = json_object_get(f, "hourly"), *d = json_object_get(f, "daily");
    auto num = [](const json_t* v) { return (int)std::lround(json_number_value(v)); };
    auto at = [&](json_t* t, const char* k, size_t i) { return num(json_array_get(json_object_get(t, k), i)); };
    auto word = [](json_t* t, const char* k, size_t i) { const char* s = json_string_value(json_array_get(json_object_get(t, k), i)); return std::string(s ? s : ""); };
    const char* label = "";
    o.icon = sky(num(json_object_get(c, "weather_code")), label);
    o.label = label;
    o.now = num(json_object_get(c, "temperature_2m"));
    o.feels = num(json_object_get(c, "apparent_temperature"));
    o.wind = num(json_object_get(c, "wind_speed_10m"));
    o.humidity = num(json_object_get(c, "relative_humidity_2m"));
    const std::string now = str(c, "time").substr(0, 13);  // « 2026-12-24T16 »
    for (size_t i = 0; i < json_array_size(json_object_get(h, "time")) && o.hours.size() < 24; i++) {
        const std::string t = word(h, "time", i);
        if (t.size() < 13 || t.substr(0, 13) < now) continue;
        o.hours.push_back({std::to_string(atoi(t.c_str() + 11)) + " h", at(h, "temperature_2m", i), sky(at(h, "weather_code", i), label), at(h, "precipitation_probability", i)});
    }
    static const char* D[] = {"Dimanche", "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi"};
    for (size_t i = 0; i < json_array_size(json_object_get(d, "time")); i++)
        o.days.push_back({i ? D[(isoToMs(word(d, "time", i) + "T00:00:00Z") / 86400000 + 4) % 7] : "Aujourd'hui", at(d, "temperature_2m_max", i), at(d, "temperature_2m_min", i), sky(at(d, "weather_code", i), label), at(d, "precipitation_probability_max", i)});
    const std::string up = word(d, "sunrise", 0), down = word(d, "sunset", 0);
    if (up.size() > 15) o.sunrise = up.substr(11, 5);
    if (down.size() > 15) o.sunset = down.substr(11, 5);
    json_decref(f);
    if (o.hours.empty() || o.days.empty()) return false;
    err.clear();
    return true;
}

bool radios(const std::string& name, std::vector<RadioHit>& out, std::string& err)
{
    json_t* j = nullptr;
    for (const char* host : {"all.api.radio-browser.info", "de1.api.radio-browser.info"})
        if (!j) j = get(std::string("https://") + host + "/json/stations/search?limit=60&hidebroken=true&order=clickcount&reverse=true&name=" + urlEncode(name));
    out.clear();
    if (!json_is_array(j)) {
        json_decref(j);
        err = "Annuaire des radios inaccessible.";
        return false;
    }
    size_t i;
    json_t* x;
    json_array_foreach(j, i, x)
    {
        const std::string codec = str(x, "codec"), url = str(x, "url_resolved").empty() ? str(x, "url") : str(x, "url_resolved");
        if (codec != "MP3" && codec.compare(0, 3, "AAC") != 0) continue;  // les autres formats ne sont pas lus
        RadioHit h;
        h.name = trim(str(x, "name"));
        for (char& c : h.name) if (c == '|' || c == '\n' || c == '\r') c = ' ';
        h.url = trim(url);
        const int rate = (int)json_number_value(json_object_get(x, "bitrate"));
        h.sub = str(x, "country") + (rate ? (str(x, "country").empty() ? "" : " · ") + std::to_string(rate) + " kb/s" : "");
        h.image = str(x, "favicon");
        if (h.image.size() > 4 && h.image.compare(h.image.size() - 4, 4, ".ico") == 0) h.image.clear();  // format d'icône non lu
        bool twice = false;
        for (auto& o : out) twice = twice || o.url == h.url || o.name == h.name;
        if (!h.name.empty() && h.url.compare(0, 4, "http") == 0 && h.url.find_first_of("\r\n") == std::string::npos && !twice && out.size() < 30) out.push_back(h);
    }
    json_decref(j);
    if (out.empty()) err = "Aucune radio trouvée.";
    return !out.empty();
}

int durationIn(const std::string& s) { return duration(words(s)); }

std::string pictureOf(const std::string& what)
{
    Card c;
    return wikipedia(what, "", c) ? c.image : "";
}

bool makeCard(const std::string& q, const std::string& a, Card& out, const std::string& home)
{
    if (aboutTimer(q) || aboutTimer(a)) return false;
    if (aboutWeather(q) || (q.empty() && aboutWeather(a))) {
        std::string city = cityOf(q, a);
        if (city.empty()) city = home;
        LOG("fiche: meteo, ville %s", city.empty() ? "inconnue" : "trouvee");
        return !city.empty() && weather(city, out);
    }
    std::string s = subject(q);
    if (s.empty() && q.empty()) s = subjectOfAnswer(a);
    if (s.empty()) return false;
    bool ok = wikipedia(s, a, out);
    LOG("fiche: wikipedia %s, image %d", ok ? "trouvee" : "sans resultat", !out.image.empty());
    return ok;
}
} // namespace smart
