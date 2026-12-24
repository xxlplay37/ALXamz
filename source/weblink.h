#pragma once
// Petite page web servie par la 3DS sur le Wi-Fi local, pour relier le compte depuis un téléphone.
// Le mot de passe Amazon ne passe jamais par la 3DS : on ne reçoit que l'adresse d'arrivée.
#include "amazon.h"
#include <atomic>

namespace weblink {
constexpr int PORT = 8080;
enum class Result { Cancelled, Linked, Synced, Error };  // Synced : un PC a reçu les comptes
// Bloque jusqu'à la liaison du compte ou `cancel`. À appeler sur le thread réseau.
// onCode reçoit le code à afficher pour la synchronisation avec un PC.
Result run(Amazon& az, const std::atomic<bool>& cancel, std::string& err, void (*onCode)(const std::string&) = nullptr);
}
