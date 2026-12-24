#include "recipe.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include "smart.h"
#include "util.h"
#include <cstring>
#include <initializer_list>
#include <jansson.h>

#define BOOK "Livre de cuisine/"

namespace recipe {
static bool has(const std::string& s, std::initializer_list<const char*> l)
{
    for (auto k : l)
        if (s.find(k) != std::string::npos) return true;
    return false;
}

std::string wanted(const std::string& q, bool loose)
{
    std::string s = normalizeCommand(q), x;
    size_t p = s.find("recette");
    if (p != std::string::npos) {
        x = s.substr(p + 7);
        if (!x.empty() && x[0] == 's') x.erase(0, 1);
        x = trim(x);
        bool of = false;
        for (const char* a : {"de la ", "de l'", "des ", "du ", "de ", "d'", "pour faire ", "pour "})
            if (!of && x.compare(0, strlen(a), a) == 0) {
                x = x.substr(strlen(a));
                of = true;
            }
        if (!of) {
            if (!loose || x.empty()) return "";
            for (const char* a : {"à ", "en ", "est ", "avec ", "facile", "rapide", "simple", "au ", "et ", "que ", "qui "})
                if (x.compare(0, strlen(a), a) == 0) return "";
        }
    } else
        for (const char* a : {"comment faire ", "comment cuisiner ", "comment préparer ", "comment on fait ", "comment fait-on ", "je veux cuisiner ", "je veux faire "})
            if (x.empty() && s.compare(0, strlen(a), a) == 0) x = s.substr(strlen(a));
    for (const char* a : {"des ", "du ", "de la ", "un ", "une ", "le ", "la ", "les ", "l'"})
        if (x.compare(0, strlen(a), a) == 0) {
            x = x.substr(strlen(a));
            break;
        }
    for (const char* end : {" pour ", " s'il te", " s'il vous", " sur ", " avec les ingrédients", ". ", ", ", " ?"}) x = x.substr(0, x.find(end));
    x = trim(x);
    return x.size() < 3 || x.size() > 60 || has(x, {"cuisine", "jour", "semaine"}) ? "" : x;
}

static json_t* get(const std::string& args, std::string& err)
{
    net::Request q;
    q.url = "https://fr.wikibooks.org/w/api.php?action=query&format=json&formatversion=2&" + args;
    q.media = true;
    q.timeoutS = 15;
    q.headers = {"User-Agent: ALXamz/1.0 (Nintendo 3DS homebrew)", "Accept: application/json"};
    net::Response r = net::send(q);
    json_t* j = r.ok() ? json_loadb(r.body.data(), r.body.size(), 0, nullptr) : nullptr;
    if (!j) err = r.status == 429 || r.ok() ? "Wikilivres est très demandé. Réessaie dans une minute." : "Recettes inaccessibles. Vérifie le Wi-Fi.";
    return j;
}
static std::string str(const json_t* o, const char* k)
{
    const char* s = json_string_value(json_object_get(o, k));
    return s ? trim(s) : "";
}

bool search(const std::string& dish, std::vector<RecipeRef>& out, std::string& err)
{
    json_t* j = get("generator=search&gsrlimit=15&prop=info%7Cpageimages&piprop=thumbnail&pilimit=15&pithumbsize=" THUMB "&gsrsearch=" + urlEncode(dish + " intitle:\"Livre de cuisine\""), err);
    if (!j) return false;
    json_t *pages = json_object_get(json_object_get(j, "query"), "pages"), *p;
    size_t i;
    std::vector<std::pair<int, RecipeRef>> found;
    json_array_foreach(pages, i, p)
    {
        RecipeRef r;
        r.page = str(p, "title");
        r.image = str(json_object_get(p, "thumbnail"), "source");
        if (r.page.compare(0, strlen(BOOK), BOOK) != 0) continue;
        r.title = r.page.substr(strlen(BOOK));
        if (r.title.find('/') != std::string::npos || r.title.compare(0, 8, "Recettes") == 0 || r.title.compare(0, 5, "Liste") == 0) continue;  // sommaires
        found.push_back({(int)json_number_value(json_object_get(p, "index")), r});
    }
    json_decref(j);
    // Ordre de pertinence donné par le site, avec d'abord les titres qui contiennent le plat demandé.
    std::string want = normalizeCommand(dish);
    if (want.size() > 4 && want.back() == 's') want.pop_back();
    out.clear();
    for (int pass = 0; pass < 2; pass++)
        for (int k = 1; k <= 15; k++)
            for (auto& f : found)
                if (f.first == k && (normalizeCommand(f.second.title).find(want) != std::string::npos) == (pass == 0)) out.push_back(f.second);
    LOG("recettes: %u trouvees", (unsigned)out.size());
    if (out.empty()) err = "Aucune recette trouvée pour « " + dish + " ».";
    return !out.empty();
}

static std::string clean(std::string s)
{
    s = trim(s);
    while (!s.empty() && strchr(",;", s.back())) s = trim(s.substr(0, s.size() - 1));
    while (!s.empty() && strchr("-*#", s[0])) s = trim(s.substr(1));
    return s;
}

bool parse(const std::string& x, Recipe& r)
{
    enum { Skip, Ingredients, Steps } where = Skip;
    r.ingredients.clear();
    r.steps.clear();
    std::string group;  // sous-partie : « Pour la pâte »
    for (size_t p = 0; p <= x.size();) {
        size_t e = std::min(x.find('\n', p), x.size());
        std::string l = trim(x.substr(p, e - p));
        p = e + 1;
        if (l.empty()) continue;
        if (l.compare(0, 2, "==") == 0) {
            size_t depth = l.find_first_not_of('=');
            std::string h = trim(l.substr(std::min(depth, l.size())));
            while (!h.empty() && (h.back() == '=' || h.back() == ' ')) h.pop_back();
            std::string n = normalizeCommand(h);
            if (has(n, {"ingrédient"})) where = Ingredients;
            else if (has(n, {"préparation", "recette", "cuisson", "étape", "réalisation", "montage", "dressage", "finition", "service", "confection", "procédé", "déroulement", "assemblage"})) where = Steps;
            else if (depth <= 2) where = Skip;
            group = depth > 2 ? h : "";
            continue;
        }
        l = clean(l);
        if (l.size() < 2 || where == Skip) continue;
        if (where == Ingredients) {
            if (!group.empty()) r.ingredients.push_back(group + " :");
            group.clear();
            if (r.ingredients.size() < 40) r.ingredients.push_back(l);
            continue;
        }
        if (!group.empty()) l = group + " : " + l;
        group.clear();
        // Paragraphe trop long pour l'écran : coupé entre deux phrases.
        while (l.size() > 260) {
            size_t c = l.rfind(". ", 260);
            if (c == std::string::npos || c < 60) c = l.find(". ", 60);
            if (c == std::string::npos) break;
            r.steps.push_back(l.substr(0, c + 1));
            l = trim(l.substr(c + 2));
        }
        if (l.size() > 1 && r.steps.size() < 40) r.steps.push_back(l);
    }
    return r.ingredients.size() >= 2 && !r.steps.empty();
}

bool load(const std::string& page, Recipe& r, std::string& err)
{
    json_t* j = get("redirects=1&prop=extracts%7Cpageimages&piprop=thumbnail&pithumbsize=" THUMB "&explaintext=1&titles=" + urlEncode(page), err);
    if (!j) return false;
    json_t* p = json_array_get(json_object_get(json_object_get(j, "query"), "pages"), 0);
    r = Recipe();
    r.page = page;
    r.title = page.substr(std::min(page.size(), strlen(BOOK)));
    r.image = str(json_object_get(p, "thumbnail"), "source");
    const std::string text = str(p, "extract");
    json_decref(j);
    bool ok = parse(text, r);
    LOG("recette: %u octets, %u ingredients, %u etapes, image %d", (unsigned)text.size(), (unsigned)r.ingredients.size(), (unsigned)r.steps.size(), !r.image.empty());
    if (!ok) {
        err = "Cette page n'est pas une recette complète.";
        return false;
    }
    if (r.image.empty()) r.image = smart::pictureOf(r.title);  // photo du plat sur Wikipédia
    return true;
}

int timerIn(const std::string& step)
{
    std::string s = normalizeCommand(step);
    for (size_t p = 0; p < s.size();) {
        size_t e = s.size();
        for (const char* k : {" puis ", ". ", ", ", "; ", " et laiss", " ou "}) e = std::min(e, s.find(k, p));
        int d = smart::durationIn(s.substr(p, e - p));
        if (d >= 20) return d;
        p = e + 2;
    }
    return 0;
}
} // namespace recipe
