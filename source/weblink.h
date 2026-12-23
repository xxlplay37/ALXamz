#pragma once
// Petite page web servie par la 3DS sur le Wi-Fi local, pour relier le compte depuis un téléphone.
// Le mot de passe Amazon ne passe jamais par la 3DS : on ne reçoit que l'adresse d'arrivée.
#include "amazon.h"
#include <atomic>

namespace weblink {
constexpr int PORT = 8080;
enum class Result { Cancelled, Linked, Error };
// Bloque jusqu'à la liaison du compte ou `cancel`. À appeler sur le thread réseau.
Result run(Amazon& az, const std::atomic<bool>& cancel, std::string& err);
}
