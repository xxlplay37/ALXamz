#pragma once
// Recettes du « Livre de cuisine » de Wikilivres (CC BY-SA), en français. Testé sur PC.
#include <string>
#include <vector>

struct Recipe {
    std::string page, title, image;  // page : titre exact sur Wikilivres
    std::vector<std::string> ingredients, steps;
};
struct RecipeRef { std::string page, title, image = {}; };  // image : vignette, si le site en a une

namespace recipe {
std::string wanted(const std::string& question, bool loose = false);  // loose : accepte aussi « recette crêpes »
//  // « recette de crêpes », « comment faire des gaufres » -> le plat ; "" sinon
bool search(const std::string& dish, std::vector<RecipeRef>& out, std::string& err);
bool load(const std::string& page, Recipe& r, std::string& err);
bool parse(const std::string& extract, Recipe& r);  // false s'il manque les ingrédients ou les étapes
int timerIn(const std::string& step);               // première durée citée, en secondes, 0 si aucune
}
