#pragma once
// Client de l'API non officielle d'Alexa (même protocole que les projets alexa-cookie2 / alexa-remote2).
// Tout s'exécute sur le thread réseau.
#include <string>
#include <vector>

struct Device {
    std::string name, serial, type, customerId, family;
    bool online = false;
    bool speaker = false;  // Echo, Fire TV... : peut exécuter une commande vocale
};

struct Settings {  // enregistré dans DATA_DIR/config.json
    std::string refreshToken, amazonPage = "amazon.fr", deviceSerial, lastDevice;
    std::string sttKey, sttUrl = "https://api.groq.com/openai/v1/audio/transcriptions", sttModel = "whisper-large-v3-turbo";
};

class Amazon {
public:
    Settings cfg;
    std::vector<Device> devices;

    void load();
    bool save() const;
    bool linked() const { return !cfg.refreshToken.empty(); }

    // Connexion : adresse à ouvrir dans un navigateur, puis adresse d'arrivée copiée par l'utilisateur.
    std::string loginUrl();
    bool finishLogin(const std::string& pastedUrl, std::string& err);
    void unlink();

    bool connect(std::string& err);       // jeton -> cookies -> csrf -> liste des appareils
    bool sendCommand(const Device& dev, const std::string& text, std::string& err);
    // Réponse écrite d'Alexa à la dernière commande (historique vocal). "" si rien trouvé.
    std::string readAnswer(const Device& d, const std::string& command);
    std::string accessToken(bool fresh, std::string& err);  // jeton pour le service vocal
    bool declareCapabilities(const std::string& token, const std::string& json);
    bool transcribe(const std::string& wav, std::string& text, std::string& err);

private:
    std::string cookie_, csrf_, base_, privacyCsrf_, access_;
    long long accessUntil_ = 0;
    std::string verifier_, clientId_;
    long long sentAtMs_ = 0;  // heure du serveur au moment de la commande

    std::string api(const std::string& method, const std::string& path, const std::string& body, long& status, std::string& err);
    bool fetchDevices(std::string& err);
};
