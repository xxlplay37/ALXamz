#pragma once
// Client de l'API non officielle d'Alexa (même protocole que les projets alexa-cookie2 / alexa-remote2).
// Tout s'exécute sur le thread réseau.
#include "card.h"
#include <functional>
#include <string>
#include <vector>

struct Device {
    std::string name, serial, type, customerId, family;
    bool online = false;
    bool speaker = false;  // Echo, Fire TV... : peut exécuter une commande vocale
};

// Fonctions de l'application Alexa : maison connectée, listes, routines et skills du compte.
struct HomeDevice {
    std::string id, appliance, name, category;  // id : pour commander ; appliance : pour lire l'état
    bool online = true, power = false, dim = false;  // power, dim : ce qu'on peut commander
    bool on = false;
    int bright = -1;       // 0 à 100, -1 : inconnu
    bool color = false, white = false, thermo = false, scene = false;
    float target = 0;      // consigne du thermostat, 0 : inconnue
    std::string scale;     // CELSIUS ou FAHRENHEIT
    std::string info;      // température, etc.
};
struct ListInfo { std::string id, name; int count = 0; };
struct ListItem { std::string id, name, version; bool done = false; };
struct Routine { std::string id, name, phrase, sequence; };
struct Skill { std::string id, name, asin; };

constexpr int MAX_PROFILES = 6;
struct SavedProfile {  // un compte enregistré sur la console
    int slot = 0;
    std::string name, photo;
    int prime = -1;  // 1 : abonné, 0 : non, -1 : inconnu
};

struct Settings {  // un fichier par compte : DATA_DIR/comptes/<numéro>.json
    std::string name, photo;           // prénom affiché et photo choisie sur la carte SD
    int prime = -1;                    // lu chez Amazon
    long long checkedAt = 0;           // dernière lecture du profil
    std::string refreshToken, amazonPage = "amazon.fr", deviceSerial, lastDevice;
    int textVariant = -1;  // forme de commande écrite acceptée par Amazon
    std::string ical;      // lien iCal privé du calendrier
    std::string sttKey, sttUrl = "https://api.groq.com/openai/v1/audio/transcriptions", sttModel = "whisper-large-v3-turbo";
};

class Amazon {
public:
    Settings cfg;
    std::vector<Device> devices;

    int slot = 1;
    void load(int slot);                      // change de compte ; vide si le numéro est libre
    static std::vector<SavedProfile> profiles();   // comptes enregistrés
    static int freeSlot();                    // 0 si complet
    void refreshProfile(bool force);          // nom et abonnement Prime, au plus une fois par jour
    bool save() const;
    bool linked() const { return !cfg.refreshToken.empty(); }

    // Connexion : adresse à ouvrir dans un navigateur, puis adresse d'arrivée copiée par l'utilisateur.
    std::string loginUrl();
    bool finishLogin(const std::string& pastedUrl, std::string& err);
    void unlink();

    bool connect(std::string& err);       // jeton -> cookies -> csrf -> liste des appareils
    bool launchSkill(const std::string& id, std::string& err);  // sur cette console, par son identifiant
    bool sendCommand(const Device& dev, const std::string& text, std::string& err);
    // Réponse écrite d'Alexa à la dernière commande (historique vocal). "" si rien trouvé.
    std::string readAnswer(const Device& d, const std::string& command);
    // Dernier échange de l'historique : ce qu'Alexa a compris et ce qu'elle a répondu. needAnswer : attend aussi la réponse.
    bool readHistory(const Device& d, const std::string& command, bool needAnswer, std::string& asked, std::string& answer);
    std::function<bool()> interrupted;                         // vrai : une nouvelle demande attend, on abandonne
    void markSent(long long serverMs) { if (serverMs) sentAtMs_ = serverMs; }
    // Minuteurs, alarmes et rappels que le compte attribue à cette 3DS.
    struct Notice { std::string id, type; long long leftMs; };
    std::vector<Notice> notices();
    bool nowPlaying(NowPlaying& n);  // morceau en cours sur cette 3DS, d'après le compte

    bool homeDevices(std::vector<HomeDevice>& out, std::string& err);
    // turnOn, turnOff, setBrightness (0 à 100), setColor (red...), setColorTemperature (warm_white...), setTargetTemperature, sceneActivate
    bool homeSet(const HomeDevice& d, const std::string& action, const std::string& value, std::string& err);
    bool homeDiscover(std::string& err);
    bool lists(std::vector<ListInfo>& out, std::string& err);
    bool listItems(const std::string& list, std::vector<ListItem>& out, std::string& err);
    bool listAdd(const std::string& list, const std::string& text, std::string& err);
    bool listCheck(const std::string& list, const ListItem& it, bool done, std::string& err);
    bool listDelete(const std::string& list, const ListItem& it, std::string& err);
    bool routines(std::vector<Routine>& out, std::string& err);
    bool runRoutine(const Routine& r, std::string& err);
    bool skills(std::vector<Skill>& out, std::string& err);
    std::string accessToken(bool fresh, std::string& err);  // jeton pour le service vocal
    bool declareCapabilities(const std::string& token, const std::string& json);
    bool transcribe(const std::string& wav, std::string& text, std::string& err);

private:
    std::string cookie_, csrf_, base_, privacyCsrf_, access_;
    long long accessUntil_ = 0;
    std::string verifier_, clientId_;
    bool connecting_ = false;
    long long sentAtMs_ = 0;  // heure du serveur au moment de la commande
    long long lastServerMs_ = 0;  // heure du serveur à la dernière réponse

    std::string api(const std::string& method, const std::string& path, const std::string& body, long& status, std::string& err, const char* accept = nullptr);
    bool fetchDevices(std::string& err);
};
