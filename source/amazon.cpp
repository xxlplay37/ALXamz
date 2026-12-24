#include "amazon.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include "util.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <jansson.h>
#include <map>
#include <sys/stat.h>

// Valeurs attendues par Amazon (application Alexa pour iOS), reprises d'alexa-cookie2 5.0.7.
#define APP_VERSION "2.2.651540.0"
#define DEVICE_TYPE "A2IVLV5VM2W81"
#define APP_NAME "Nintendo 3DS"
static const char* UA_APP = "User-Agent: AmazonWebView/Amazon Alexa/" APP_VERSION "/iOS/18.3.1/iPhone";
static const char* UA_API = "User-Agent: AppleWebKit PitanguiBridge/2.2.595606.0-[HARDWARE=iPhone14_7][SOFTWARE=17.4.1][DEVICE=iPhone]";
static const char* LANG = "Accept-Language: fr-FR";
#define PROFILE_DIR DATA_DIR "/comptes"
static std::string profileFile(int slot) { return std::string(PROFILE_DIR "/") + std::to_string(slot) + ".json"; }

using Jar = std::map<std::string, std::string>;

namespace {
struct Json {  // json_t libéré automatiquement
    json_t* p;
    explicit Json(const std::string& s) : p(json_loadb(s.data(), s.size(), 0, nullptr)) {}
    explicit Json(json_t* j) : p(j) {}
    ~Json() { json_decref(p); }
    Json(const Json&) = delete;
    Json& operator=(const Json&) = delete;
};

std::string str(const json_t* o, const char* k)
{
    const char* s = json_string_value(json_object_get(o, k));
    return s ? s : "";
}

json_t* path(json_t* o, std::initializer_list<const char*> keys)
{
    for (const char* k : keys) o = json_object_get(o, k);
    return o;
}

std::string dump(const json_t* j)
{
    char* s = json_dumps(j, JSON_COMPACT);
    std::string o = s ? s : "";
    free(s);
    return o;
}

void addCookies(Jar& jar, const net::Response& r)
{
    for (auto& c : r.cookies)
        if (!c.second.empty() && c.second != "\"\"" && c.second != "-") jar[c.first] = c.second;
}

void addCookies(Jar& jar, const json_t* arr)
{
    size_t i;
    json_t* c;
    json_array_foreach(arr, i, c) if (!str(c, "Name").empty()) jar[str(c, "Name")] = str(c, "Value");
}

std::string cookieHeader(const Jar& jar)
{
    std::string o;
    for (auto& c : jar) o += (o.empty() ? "" : "; ") + c.first + "=" + c.second;
    return o;
}

std::string netError(const net::Response& r, const char* what)
{
    if (r.status == 0) return std::string(what) + " : " + r.error;
    return std::string(what) + " : erreur HTTP " + std::to_string(r.status);
}
} // namespace

std::vector<SavedProfile> Amazon::profiles()
{
    mkdir(PROFILE_DIR, 0777);
    // Première version avec plusieurs comptes : l'ancien fichier devient le compte 1.
    if (FILE* f = fopen(DATA_DIR "/config.json", "rb")) {
        fclose(f);
        FILE* g = fopen(profileFile(1).c_str(), "rb");
        if (g) fclose(g);
        else if (rename(DATA_DIR "/config.json", profileFile(1).c_str()) == 0) LOG("comptes: ancien compte repris");
    }
    std::vector<SavedProfile> out;
    for (int i = 1; i <= MAX_PROFILES; i++) {
        Amazon a;
        a.load(i);
        if (!a.linked()) continue;
        SavedProfile p;
        p.slot = i;
        p.name = a.cfg.name.empty() ? "Compte " + std::to_string(i) : a.cfg.name;
        p.photo = a.cfg.photo;
        p.prime = a.cfg.prime;
        out.push_back(p);
    }
    return out;
}

int Amazon::freeSlot()
{
    auto all = profiles();
    for (int i = 1; i <= MAX_PROFILES; i++) {
        bool used = false;
        for (auto& p : all) used = used || p.slot == i;
        if (!used) return i;
    }
    return 0;
}

void Amazon::load(int number)
{
    slot = number;
    cfg = Settings();
    devices.clear();
    cookie_.clear();
    csrf_.clear();
    privacyCsrf_.clear();
    access_.clear();
    verifier_.clear();
    base_.clear();
    FILE* f = fopen(profileFile(slot).c_str(), "rb");
    if (!f) return;
    std::string s;
    char buf[1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    Json j(s);
    if (!j.p) {
        LOG("fichier du compte illisible");
        return;
    }
    auto get = [&](const char* k, std::string& v) {
        std::string x = str(j.p, k);
        if (!x.empty()) v = x;
    };
    get("name", cfg.name);
    get("photo", cfg.photo);
    auto num = [&](const char* k, long long def) { return json_is_integer(json_object_get(j.p, k)) ? (long long)json_integer_value(json_object_get(j.p, k)) : def; };
    cfg.prime = (int)num("prime", -1);
    cfg.checkedAt = num("checked_at", 0);
    if (num("prime_manual", 0)) cfg.prime = -1, cfg.checkedAt = 0;  // ancien réglage à la main : à relire chez Amazon
    get("refresh_token", cfg.refreshToken);
    get("amazon_page", cfg.amazonPage);
    get("device_serial", cfg.deviceSerial);
    get("last_target", cfg.lastDevice);
    get("ical", cfg.ical);
    get("stt_key", cfg.sttKey);
    if (json_is_integer(json_object_get(j.p, "text_variant"))) cfg.textVariant = (int)json_integer_value(json_object_get(j.p, "text_variant"));
    get("stt_url", cfg.sttUrl);
    get("stt_model", cfg.sttModel);
}

bool Amazon::save() const
{
    Json j(json_pack("{ss ss si sI ss si ss ss ss ss ss ss ss}", "name", cfg.name.c_str(), "photo", cfg.photo.c_str(), "prime", cfg.prime, "checked_at", (json_int_t)cfg.checkedAt,
                     "ical", cfg.ical.c_str(), "text_variant", cfg.textVariant, "refresh_token", cfg.refreshToken.c_str(), "amazon_page", cfg.amazonPage.c_str(),
                     "device_serial", cfg.deviceSerial.c_str(), "last_target", cfg.lastDevice.c_str(), "stt_key", cfg.sttKey.c_str(),
                     "stt_url", cfg.sttUrl.c_str(), "stt_model", cfg.sttModel.c_str()));
    if (!j.p) return false;
    // Fichier temporaire puis renommage : une coupure ne fait pas perdre le compte.
    const std::string path = profileFile(slot), tmp = path + ".tmp";
    mkdir(PROFILE_DIR, 0777);
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    std::string s = dump(j.p);
    bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
    ok = fclose(f) == 0 && ok;
    if (!ok) return false;
    remove(path.c_str());
    return rename(tmp.c_str(), path.c_str()) == 0;
}

void Amazon::unlink()
{
    cfg.refreshToken.clear();
    cookie_.clear();
    access_.clear();
    csrf_.clear();
    devices.clear();
    remove(profileFile(slot).c_str());
    cfg = Settings();
}

std::string Amazon::loginUrl()
{
    if (verifier_.empty()) {
        std::string id = randomBytes(16), v = randomBytes(32);
        if (id.empty() || v.empty()) return "";
        verifier_ = base64Url(v);
        std::string hex = toHex((const unsigned char*)id.data(), id.size(), true) + "#" DEVICE_TYPE;
        clientId_ = toHex((const unsigned char*)hex.data(), hex.size(), false);
    }
    // La page amazon.com accepte les comptes de tous les pays ; le vrai pays est lu ensuite.
    return "https://www.amazon.com/ap/signin?openid.return_to=https%3A%2F%2Fwww.amazon.com%2Fap%2Fmaplanding"
           "&openid.assoc_handle=amzn_dp_project_dee_ios"
           "&openid.identity=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0%2Fidentifier_select"
           "&pageId=amzn_dp_project_dee_ios&accountStatusPolicy=P1"
           "&openid.claimed_id=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0%2Fidentifier_select"
           "&openid.mode=checkid_setup&openid.ns.oa2=http%3A%2F%2Fwww.amazon.com%2Fap%2Fext%2Foauth%2F2"
           "&openid.oa2.client_id=device%3A" + clientId_ +
           "&openid.ns.pape=http%3A%2F%2Fspecs.openid.net%2Fextensions%2Fpape%2F1.0&openid.oa2.response_type=code"
           "&openid.ns=http%3A%2F%2Fspecs.openid.net%2Fauth%2F2.0&openid.pape.max_auth_age=0"
           "&openid.oa2.scope=device_auth_access&openid.oa2.code_challenge_method=S256"
           "&openid.oa2.code_challenge=" + base64Url(sha256(verifier_)) + "&language=fr_FR";
}

bool Amazon::finishLogin(const std::string& pasted, std::string& err)
{
    std::string code = urlDecode(queryParam(pasted, "openid.oa2.authorization_code"), false);
    if (code.empty()) {
        err = "Cette adresse ne contient pas le code d'Amazon. Copie l'adresse complète de la page d'arrivée (elle contient « maplanding »).";
        return false;
    }
    if (verifier_.empty()) {
        err = "Connexion expirée. Recommence à l'étape 1.";
        return false;
    }
    if (cfg.deviceSerial.empty()) {
        std::string s = randomBytes(16);
        if (s.empty()) {
            err = "Générateur aléatoire indisponible.";
            return false;
        }
        cfg.deviceSerial = toHex((const unsigned char*)s.data(), s.size(), false);
    }
    Json reg(json_pack(
        "{s[ss] s{s[] ss} s{ss ss ss ss ss ss ss ss ss} s{ss ss ss ss ss} s{} s[sss]}",
        "requested_extensions", "device_info", "customer_info",
        "cookies", "website_cookies", "domain", ".amazon.com",
        "registration_data", "domain", "Device", "app_version", APP_VERSION, "device_type", DEVICE_TYPE,
        "device_name", "%FIRST_NAME%'s%DUPE_STRATEGY_1ST%" APP_NAME, "os_version", "18.3.1",
        "device_serial", cfg.deviceSerial.c_str(), "device_model", "iPhone", "app_name", APP_NAME, "software_version", "1",
        "auth_data", "client_id", clientId_.c_str(), "authorization_code", code.c_str(), "code_verifier", verifier_.c_str(),
        "code_algorithm", "SHA-256", "client_domain", "DeviceLegacy",
        "user_context_map", "requested_token_type", "bearer", "mac_dms", "website_cookies"));
    if (!reg.p) {
        err = "Erreur interne (requête d'enregistrement).";
        return false;
    }
    net::Request q;
    q.method = "POST";
    q.url = "https://api.amazon.com/auth/register";
    q.body = dump(reg.p);
    q.headers = {UA_APP, LANG, "Content-Type: application/json", "Accept: application/json", "x-amzn-identity-auth-domain: api.amazon.com"};
    net::Response r = net::send(q);
    verifier_.clear();  // code à usage unique : un nouvel essai repart de zéro

    Json j(r.body);
    json_t* tokens = path(j.p, {"response", "success", "tokens"});
    std::string refresh = str(json_object_get(tokens, "bearer"), "refresh_token");
    if (refresh.empty()) {
        std::string code2 = str(path(j.p, {"response", "error"}), "code");
        err = netError(r, "Amazon refuse l'enregistrement") + (code2.empty() ? "" : " (" + code2 + ")") + ". Recommence à l'étape 1.";
        LOG("register: refuse, code %s", code2.c_str());
        return false;
    }
    cfg.refreshToken = refresh;
    json_t* who = path(j.p, {"response", "success", "extensions", "customer_info"});
    cfg.name = str(who, "given_name").empty() ? str(who, "name") : str(who, "given_name");

    // Pays du compte (amazon.fr, amazon.de...).
    Jar jar;
    addCookies(jar, r);
    addCookies(jar, json_object_get(tokens, "website_cookies"));
    net::Request me;
    me.url = "https://alexa.amazon.com/api/users/me?platform=ios&version=" APP_VERSION;
    me.cookie = cookieHeader(jar);
    me.headers = {UA_APP, LANG, "Accept: application/json"};
    net::Response mr = net::send(me);
    Json mj(mr.body);
    std::string market = str(mj.p, "marketPlaceDomainName");  // "www.amazon.fr"
    size_t p = market.find("amazon.");
    if (p != std::string::npos) cfg.amazonPage = market.substr(p);
    LOG("compte lie, page %s", cfg.amazonPage.c_str());
    if (!save()) LOG("compte : ecriture impossible");
    return true;
}

bool Amazon::connect(std::string& err)
{
    struct Flag {
        bool& b;
        explicit Flag(bool& x) : b(x) { b = true; }
        ~Flag() { b = false; }
    } flag(connecting_);
    const std::string page = cfg.amazonPage;
    net::Request q;
    q.method = "POST";
    q.url = "https://www." + page + "/ap/exchangetoken/cookies";
    q.headers = {UA_APP, LANG, "Content-Type: application/x-www-form-urlencoded", "Accept: */*", "x-amzn-identity-auth-domain: api." + page};
    q.body = "di.os.name=iOS&app_version=" APP_VERSION "&domain=." + page + "&source_token=" + urlEncode(cfg.refreshToken) +
             "&requested_token_type=auth_cookies&source_token_type=refresh_token&di.hw.version=iPhone&di.sdk.version=6.12.4"
             "&app_name=" + urlEncode(APP_NAME) + "&di.os.version=16.6";
    net::Response r = net::send(q);
    Json j(r.body);
    json_t* list = json_object_get(path(j.p, {"response", "tokens", "cookies"}), ("." + page).c_str());
    if (!json_is_array(list)) {
        std::string code = str(path(j.p, {"response", "error"}), "code");
        err = code == "InvalidToken" ? "Amazon ne reconnaît plus cette 3DS. Relie ton compte (SELECT)." : netError(r, "Connexion à Amazon");
        LOG("exchangetoken: %s", code.c_str());
        return false;
    }
    Jar jar;
    addCookies(jar, r);
    addCookies(jar, list);

    csrf_.clear();
    privacyCsrf_.clear();
    base_ = "https://alexa." + page;
    for (const char* p : {"/api/devices-v2/device?cached=false", "/api/language", "/spa/index.html", "/api/strings"}) {
        net::Request c;
        c.url = base_ + p;
        c.cookie = cookieHeader(jar);
        c.headers = {UA_APP, LANG, "Accept: */*", "DNT: 1", "Referer: " + base_ + "/spa/index.html", "Origin: " + base_};
        net::Response cr = net::send(c);
        addCookies(jar, cr);
        if (jar.count("csrf")) break;
        if (cr.status == 0) {
            err = netError(cr, "Connexion à Alexa");
            return false;
        }
    }
    cookie_ = cookieHeader(jar);
    if (!jar.count("csrf")) {
        err = "Alexa n'a pas donné le jeton csrf.";
        return false;
    }
    csrf_ = jar["csrf"];

    long st;
    std::string e;
    Json ep(api("GET", "/api/endpoints", "", st, e));
    std::string site = str(ep.p, "websiteApiUrl");
    if (site.compare(0, 8, "https://") == 0 && site.find("amazon.") != std::string::npos) {
        while (site.back() == '/') site.pop_back();
        base_ = site;
    }
    return fetchDevices(err);
}

std::string Amazon::api(const std::string& method, const std::string& p, const std::string& body, long& status, std::string& err, const char* accept)
{
    // Jamais connecté (Wi-Fi absent au démarrage) : on le fait maintenant.
    if (!connecting_ && cookie_.empty() && linked() && !connect(err)) {
        status = 0;
        return "";
    }
    net::Request q;
    q.method = method;
    q.url = p[0] == '/' ? base_ + p : p;
    q.body = body;
    q.cookie = cookie_;
    const std::string site = "https://alexa." + cfg.amazonPage;
    q.headers = {UA_API, LANG, accept ? accept : "Accept: application/json; charset=utf-8", "Referer: " + site + "/spa/index.html", "Origin: " + site, "csrf: " + csrf_};
    if (method != "GET") q.headers.push_back("Content-Type: application/json; charset=utf-8");
    net::Response r = net::send(q);
    status = r.status;
    if (status == 401 && !connecting_ && linked()) {  // session périmée : on se reconnecte une fois
        std::string e;
        if (connect(e)) {
            q.cookie = cookie_;
            if (p[0] == '/') q.url = base_ + p;
            for (auto& h : q.headers)
                if (h.compare(0, 6, "csrf: ") == 0) h = "csrf: " + csrf_;
            r = net::send(q);
            status = r.status;
        }
    }
    if (!r.ok()) err = netError(r, "Alexa");
    if (r.serverTimeMs) lastServerMs_ = r.serverTimeMs;
    if (r.serverTimeMs && method == "POST") sentAtMs_ = r.serverTimeMs;
    return r.body;
}

bool Amazon::fetchDevices(std::string& err)
{
    long st;
    std::string e;
    Json j(api("GET", "/api/devices-v2/device?cached=true", "", st, e));
    json_t* arr = json_object_get(j.p, "devices");
    if (!json_is_array(arr)) {
        err = e.empty() ? "Liste des appareils illisible." : e;
        return false;
    }
    devices.clear();
    size_t i;
    json_t* d;
    json_array_foreach(arr, i, d)
    {
        Device v;
        v.name = str(d, "accountName");
        v.serial = str(d, "serialNumber");
        v.type = str(d, "deviceType");
        v.customerId = str(d, "deviceOwnerCustomerId");
        v.family = str(d, "deviceFamily");
        v.online = json_is_true(json_object_get(d, "online"));
        v.speaker = v.family == "FIRE_TV";
        size_t k;
        json_t* c;
        json_array_foreach(json_object_get(d, "capabilities"), k, c)
        {
            std::string s = json_string_value(c) ? json_string_value(c) : "";
            if (s == "AUDIO_PLAYER" || s == "AMAZON_MUSIC" || s == "TUNE_IN") v.speaker = true;
        }
        if (v.serial.empty() || v.family == "WHA") continue;  // WHA : groupe multiroom
        LOG("appareil famille=%s type=%s enceinte=%d en_ligne=%d", v.family.c_str(), v.type.c_str(), v.speaker, v.online);
        devices.push_back(v);
    }
    // D'abord les enceintes en ligne. Les autres restent visibles, pour pouvoir essayer.
    std::stable_sort(devices.begin(), devices.end(), [](const Device& a, const Device& b) {
        return a.speaker * 2 + a.online > b.speaker * 2 + b.online;
    });
    return true;
}

bool Amazon::sendCommand(const Device& dev, const std::string& text, std::string& err)
{
    const Device d = dev;  // copie : connect() remplace la liste d'appareils
    for (int attempt = 0; attempt < 2; attempt++) {
        Json seq(json_pack("{ss s{ss ss ss s{ss ss ss ss ss}}}", "@type", "com.amazon.alexa.behaviors.model.Sequence", "startNode",
                           "@type", "com.amazon.alexa.behaviors.model.OpaquePayloadOperationNode", "type", "Alexa.TextCommand",
                           "skillId", "amzn1.ask.1p.tellalexa", "operationPayload", "deviceType", d.type.c_str(),
                           "deviceSerialNumber", d.serial.c_str(), "locale", "fr-FR", "customerId", d.customerId.c_str(),
                           "text", text.c_str()));
        if (!seq.p) {
            err = "Texte invalide.";
            return false;
        }
        Json req(json_pack("{ss ss ss}", "behaviorId", "PREVIEW", "sequenceJson", dump(seq.p).c_str(), "status", "ENABLED"));
        long st = 0;
        std::string body = api("POST", "/api/behaviors/preview", dump(req.p), st, err);
        if (st >= 200 && st < 300) {
            err.clear();
            return true;
        }
        LOG("preview: %.200s", body.c_str());
        if (attempt == 0 && (st == 401 || st == 403)) {  // cookies périmés : on se reconnecte une fois
            if (!connect(err)) return false;
            continue;
        }
        return false;
    }
    return false;
}

bool Amazon::launchSkill(const std::string& id, std::string& err)
{
    std::string customer;
    for (auto& d : devices)
        if (customer.empty() || d.serial == cfg.deviceSerial) customer = d.customerId;
    Json seq(json_pack("{ss s{ss ss ss sn s{s{ss ss} s{ss s{}} ss ss}}}", "@type", "com.amazon.alexa.behaviors.model.Sequence", "startNode",
                       "@type", "com.amazon.alexa.behaviors.model.OpaquePayloadOperationNode", "type", "Alexa.Operation.SkillConnections.Launch", "skillId", id.c_str(), "name",
                       "operationPayload", "targetDevice", "deviceType", DEVICE_TYPE, "deviceSerialNumber", cfg.deviceSerial.c_str(),
                       "connectionRequest", "uri", ("connection://AMAZON.Launch/" + id).c_str(), "input", "locale", "fr-FR", "customerId", customer.c_str()));
    Json req(json_pack("{ss ss ss}", "behaviorId", "PREVIEW", "sequenceJson", dump(seq.p).c_str(), "status", "ENABLED"));
    long st = 0;
    api("POST", "/api/behaviors/preview", dump(req.p), st, err);
    LOG("skill: lancement par identifiant, http %ld", st);
    return st >= 200 && st < 300;
}

std::string Amazon::readAnswer(const Device& d, const std::string& command)
{
    std::string asked, answer;
    readHistory(d, command, true, asked, answer);
    return answer;
}

bool Amazon::readHistory(const Device& d, const std::string& command, bool needAnswer, std::string& askedOut, std::string& answerOut)
{
    const std::string www = "https://www." + cfg.amazonPage;
    const std::string pageUrl = www + "/alexa-privacy/apd/activity?disableGlobalNav=true&ref=activityHistory";
    const long long sent = sentAtMs_;
    if (privacyCsrf_.empty()) {
        long st;
        std::string e, html = api("GET", pageUrl, "", st, e);
        const std::string mark = "meta name=\"csrf-token\" content=\"";
        size_t p = html.find(mark);
        if (p == std::string::npos) {
            LOG("historique: pas de jeton sur la page");
            return false;
        }
        p += mark.size();
        privacyCsrf_ = html.substr(p, html.find('"', p) - p);
    }
    for (int attempt = 0; attempt < 4; attempt++) {
        for (int k = 0; k < 25; k++) {
            if (interrupted && interrupted()) return false;
            platform::sleepMs(100);
        }
        const long long day = 24LL * 3600 * 1000;
        net::Request q;
        q.method = "POST";
        q.url = www + "/alexa-privacy/apd/rvh/customer-history-records-v2?startTime=" + std::to_string(sent - day) + "&endTime=" + std::to_string(sent + day);
        q.body = "{\"previousRequestToken\": null}";
        q.cookie = cookie_;
        q.headers = {UA_API, LANG, "Accept: application/json; charset=utf-8", "Content-Type: application/json; charset=utf-8",
                     "csrf: " + csrf_, "anti-csrftoken-a2z: " + privacyCsrf_, "Referer: " + pageUrl};
        net::Response r = net::send(q);
        if (!r.ok()) {
            privacyCsrf_.clear();
            return false;
        }
        Json j(r.body);
        size_t i;
        json_t* rec;
        LOG("historique: %u entrees", (unsigned)json_array_size(json_object_get(j.p, "customerHistoryRecords")));
        json_array_foreach(json_object_get(j.p, "customerHistoryRecords"), i, rec)
        {
            // recordKey : compte#date#type#numéro de série
            std::string key = str(rec, "recordKey");
            bool sameDevice = key.size() >= d.serial.size() && key.compare(key.size() - d.serial.size(), std::string::npos, d.serial) == 0;
            long long ts = (long long)json_number_value(json_object_get(rec, "timestamp"));
            if (ts < sent - 5000) continue;
            std::string answer, asked;
            size_t k;
            json_t* it;
            json_array_foreach(json_object_get(rec, "voiceHistoryRecordItems"), k, it)
            {
                std::string t = str(it, "recordItemType"), x = str(it, "transcriptText");
                if (t == "ALEXA_RESPONSE" || t == "TTS_REPLACEMENT_TEXT") answer += (answer.empty() ? "" : " ") + x;
                if (t == "CUSTOMER_TRANSCRIPT" || t == "ASR_REPLACEMENT_TEXT") asked += x;
            }
            bool same = !command.empty() && normalizeCommand(asked) == command;
            // À la voix, on accepte aussi un échange tout récent qui n'appartient à aucun autre appareil connu.
            bool other = false;
            for (auto& x : devices) other = other || (x.serial != d.serial && !x.serial.empty() && key.find(x.serial) != std::string::npos);
            if (command.empty() && !other) same = true;
            if (trim(needAnswer ? answer : asked).empty() || !(sameDevice || same)) continue;
            LOG("historique: trouve (essai %d, meme appareil %d, meme phrase %d)", attempt + 1, sameDevice, same);
            askedOut = trim(asked);
            answerOut = trim(answer);
            return true;
        }
    }
    LOG("historique: rien trouve");
    return false;
}

bool Amazon::transcribe(const std::string& wav, std::string& text, std::string& err)
{
    net::Response r = net::sendAudio(cfg.sttUrl, cfg.sttKey, cfg.sttModel, wav);
    Json j(r.body);
    if (!r.ok()) {
        err = r.status == 401 ? "Clé de reconnaissance vocale refusée." : netError(r, "Reconnaissance vocale");
        LOG("stt: %.200s", str(json_object_get(j.p, "error"), "message").c_str());
        return false;
    }
    text = trim(str(j.p, "text"));
    if (text.empty()) err = "Je n'ai rien entendu.";
    return !text.empty();
}

std::string Amazon::accessToken(bool fresh, std::string& err)
{
    if (!fresh && !access_.empty() && platform::nowMs() < accessUntil_) return access_;
    access_.clear();
    net::Request q;
    q.method = "POST";
    q.url = "https://api." + cfg.amazonPage + "/auth/token";
    q.headers = {UA_APP, LANG, "Content-Type: application/x-www-form-urlencoded", "Accept: application/json"};
    q.body = "app_name=" + urlEncode(APP_NAME) + "&app_version=" APP_VERSION "&di.sdk.version=6.12.4&source_token=" + urlEncode(cfg.refreshToken) +
             "&package_name=com.amazon.echo&di.hw.version=iPhone&platform=iOS&requested_token_type=access_token"
             "&source_token_type=refresh_token&di.os.name=iOS&di.os.version=16.6&current_version=6.12.4&previous_version=6.12.4";
    net::Response r = net::send(q);

    Json j(r.body);
    access_ = str(j.p, "access_token");
    if (access_.empty()) err = netError(r, "Jeton vocal");
    accessUntil_ = platform::nowMs() + (long long)(json_number_value(json_object_get(j.p, "expires_in")) * 800);
    return access_;
}

bool Amazon::declareCapabilities(const std::string& token, const std::string& json)
{
    net::Request q;
    q.method = "PUT";
    q.url = "https://api.amazonalexa.com/v1/devices/@self/capabilities";
    q.headers = {UA_APP, LANG, "Content-Type: application/json; charset=UTF-8", "Authorization: Bearer " + token};
    q.body = json;
    net::Response r = net::send(q);
    if (!r.ok()) LOG("capacites: %.200s", r.body.c_str());
    return r.ok();
}

std::vector<Amazon::Notice> Amazon::notices()
{
    std::vector<Notice> out;
    long st;
    std::string e;
    Json j(api("GET", "/api/notifications?cached=false", "", st, e));
    json_t *list = json_object_get(j.p, "notifications"), *n;
    size_t i, mine = 0;
    json_array_foreach(list, i, n)
    {
        // Ceux de cette 3DS, et ceux créés à l'instant sans appartenir à un autre appareil.
        const std::string owner = str(n, "deviceSerialNumber");
        bool other = false, fresh = lastServerMs_ && json_number_value(json_object_get(n, "createdDate")) > lastServerMs_ - 60000;
        for (auto& x : devices) other = other || (x.serial == owner && x.speaker);
        if (owner != cfg.deviceSerial && (other || !fresh)) continue;
        mine++;
        if (str(n, "status") != "ON") continue;
        Notice x;
        x.id = str(n, "id");
        std::string t = str(n, "type");
        x.type = t == "Timer" ? "TIMER" : t == "Reminder" ? "REMINDER" : "ALARM";
        x.leftMs = (long long)json_number_value(json_object_get(n, "remainingTime"));
        double at = json_number_value(json_object_get(n, "alarmTime"));
        if (x.leftMs <= 0 && at > 0 && lastServerMs_) x.leftMs = (long long)at - lastServerMs_;
        if (x.leftMs > 0 && !x.id.empty()) out.push_back(x);
    }
    LOG("notifications: http %ld, %u au total, %u pour cette 3DS, %u actives", st, (unsigned)json_array_size(list), (unsigned)mine, (unsigned)out.size());
    return out;
}

bool Amazon::nowPlaying(NowPlaying& n)
{
    long st;
    std::string e;
    Json j(api("GET", "/api/np/player?deviceSerialNumber=" + cfg.deviceSerial + "&deviceType=" DEVICE_TYPE "&screenWidth=1392", "", st, e));
    json_t *p = json_object_get(j.p, "playerInfo"), *t = json_object_get(p, "infoText");
    n = NowPlaying();
    n.title = str(t, "title");
    n.sub = str(t, "subText1");
    n.image = str(json_object_get(p, "mainArt"), "url");
    n.lengthMs = (long long)json_number_value(json_object_get(json_object_get(p, "progress"), "mediaLength")) * 1000;
    n.any = !n.title.empty();
    LOG("morceau: compte http %ld, %s", st, n.any ? "trouve" : "rien");
    return n.any;
}

// ---------------------------------------------------------------- Maison connectée
bool Amazon::homeDevices(std::vector<HomeDevice>& out, std::string& err)
{
    static const char* Q = "query Endpoints { endpoints { items { friendlyName displayCategories { primary { value } } "
                           "legacyAppliance { applianceId entityId actions applianceNetworkState isEnabled } "
                           "legacyIdentifiers { dmsIdentifier { deviceType { value { text } } } } } } }";
    Json q(json_pack("{ss}", "query", Q));
    long st;
    std::string e;
    Json j(api("POST", "/nexus/v1/graphql", dump(q.p), st, e));
    json_t *items = path(j.p, {"data", "endpoints", "items"}), *x;
    if (!json_is_array(items)) {
        err = e.empty() ? "Amazon n'a pas donné la liste des appareils." : e;
        LOG("maison: http %ld, liste absente", st);
        return false;
    }
    out.clear();
    Json ask(json_pack("{s[]}", "stateRequests"));
    size_t i, k;
    json_array_foreach(items, i, x)
    {
        json_t *a = json_object_get(x, "legacyAppliance"), *act;
        HomeDevice d;
        d.id = str(a, "entityId");
        d.appliance = str(a, "applianceId");
        d.name = str(x, "friendlyName");
        d.category = str(path(x, {"displayCategories", "primary"}), "value");
        d.online = str(json_object_get(a, "applianceNetworkState"), "reachability") != "NOT_REACHABLE";
        json_array_foreach(json_object_get(a, "actions"), k, act)
        {
            std::string s = json_string_value(act) ? json_string_value(act) : "";
            if (s == "turnOn") d.power = true;
            if (s == "setBrightness") d.dim = true;
            if (s == "setColor") d.color = true;
            if (s == "setColorTemperature") d.white = true;
            if (s == "setTargetTemperature") d.thermo = true;
            if (s == "sceneActivate") d.scene = true;
        }
        std::string type = str(path(x, {"legacyIdentifiers", "dmsIdentifier", "deviceType", "value"}), "text");
        if (d.id.empty() || d.name.empty() || type == DEVICE_TYPE || type == "A2TF17PFR55MTB") continue;  // les applications Alexa elles-mêmes
        out.push_back(d);
        if (out.size() <= 60 && !d.appliance.empty())
            json_array_append_new(json_object_get(ask.p, "stateRequests"), json_pack("{ss ss}", "entityId", d.appliance.c_str(), "entityType", "APPLIANCE"));
        if (out.size() >= 150) break;
    }
    LOG("maison: %u appareils", (unsigned)out.size());
    if (json_array_size(json_object_get(ask.p, "stateRequests"))) {
        Json s(api("POST", "/api/phoenix/state", dump(ask.p), st, e));
        json_array_foreach(json_object_get(s.p, "deviceStates"), i, x)
        {
            std::string id = str(json_object_get(x, "entity"), "entityId");
            for (auto& d : out) {
                if (d.appliance != id) continue;
                json_t* c;
                json_array_foreach(json_object_get(x, "capabilityStates"), k, c)
                {
                    Json v(std::string(json_string_value(c) ? json_string_value(c) : "{}"));
                    std::string name = str(v.p, "name");
                    json_t* val = json_object_get(v.p, "value");
                    if (name == "powerState") d.on = str(v.p, "value") == "ON";
                    else if (name == "brightness") d.bright = (int)json_number_value(val);
                    else if (name == "connectivity" && str(val, "value") == "UNREACHABLE") d.online = false;
                    else if (name == "targetSetpoint") {
                        d.target = (float)json_number_value(json_object_get(val, "value"));
                        d.scale = str(val, "scale");
                    } else if (name == "temperature") {
                        char b[24];
                        snprintf(b, sizeof(b), "%.1f °%s", json_number_value(json_object_get(val, "value")), str(val, "scale") == "FAHRENHEIT" ? "F" : "C");
                        d.info = b;
                    }
                }
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const HomeDevice& a, const HomeDevice& b) { auto rank = [](const HomeDevice& x) { return (x.power || x.thermo ? 4 : x.scene ? 2 : 0) + x.online; };
        return rank(a) > rank(b); });
    return true;
}

bool Amazon::homeSet(const HomeDevice& d, const std::string& action, const std::string& value, std::string& err)
{
    Json q(json_pack("{s[{ss ss s{ss}}]}", "controlRequests", "entityId", d.id.c_str(), "entityType", "APPLIANCE", "parameters", "action", action.c_str()));
    json_t* par = json_object_get(json_array_get(json_object_get(q.p, "controlRequests"), 0), "parameters");
    if (action == "setBrightness") json_object_set_new(par, "brightness", json_integer(atoi(value.c_str())));
    if (action == "setColor") json_object_set_new(par, "colorName", json_string(value.c_str()));
    if (action == "setColorTemperature") json_object_set_new(par, "colorTemperatureName", json_string(value.c_str()));
    if (action == "setTargetTemperature") {
        json_object_set_new(par, "targetTemperature.value", json_string(value.c_str()));
        json_object_set_new(par, "targetTemperature.scale", json_string(d.scale == "FAHRENHEIT" ? "fahrenheit" : "celsius"));
    }
    long st;
    Json j(api("PUT", "/api/phoenix/state", dump(q.p), st, err));
    std::string code = str(json_array_get(json_object_get(j.p, "errors"), 0), "code");
    LOG("maison: %s -> %ld %s", action.c_str(), st, code.c_str());
    if (!code.empty()) err = code == "ENDPOINT_UNREACHABLE" ? d.name + " ne répond pas." : d.name + " : " + code;
    return st >= 200 && st < 300 && code.empty();
}

bool Amazon::homeDiscover(std::string& err)
{
    long st;
    api("POST", "/api/phoenix/discovery", "{}", st, err);
    return st >= 200 && st < 300;
}

// ---------------------------------------------------------------- Listes
#define LISTS "/alexashoppinglists/api/v2/lists/"
bool Amazon::lists(std::vector<ListInfo>& out, std::string& err)
{
    long st;
    Json j(api("POST", "https://www." + cfg.amazonPage + LISTS "fetch", "{\"listAttributesToAggregate\":[{\"type\":\"totalActiveItemsCount\"}],\"listOwnershipType\":null}", st, err));
    json_t *a = json_object_get(j.p, "listInfoList"), *x;
    LOG("listes: http %ld, %u", st, (unsigned)json_array_size(a));
    if (!json_is_array(a)) {
        if (err.empty()) err = "Listes illisibles.";
        return false;
    }
    out.clear();
    size_t i;
    json_array_foreach(a, i, x)
    {
        ListInfo l;
        l.id = str(x, "listId");
        l.name = str(x, "listName");
        std::string type = str(x, "listType");
        if (l.name.empty()) l.name = type == "SHOP" || type == "SHOPPING_LIST" ? "Liste de courses" : type == "TODO" || type == "TO_DO" ? "Choses à faire" : type;
        std::string agg = str(json_object_get(x, "aggregatedAttributes"), "totalActiveItemsCount");
        Json c(agg.empty() ? str(x, "totalActiveItemsCount") : agg);
        l.count = (int)json_number_value(json_object_get(c.p, "count"));
        if (!l.id.empty()) out.push_back(l);
    }
    return true;
}

bool Amazon::listItems(const std::string& list, std::vector<ListItem>& out, std::string& err)
{
    long st;
    Json j(api("POST", "https://www." + cfg.amazonPage + LISTS + urlEncode(list) + "/items/fetch?limit=100", "{\"itemAttributesToProject\":[\"quantity\",\"note\"]}", st, err));
    json_t *a = json_object_get(j.p, "itemInfoList"), *x;
    LOG("liste: http %ld, %u elements", st, (unsigned)json_array_size(a));
    if (st < 200 || st >= 300) return false;
    out.clear();
    size_t i;
    json_array_foreach(a, i, x)
    {
        ListItem it;
        it.id = str(x, "itemId");
        it.name = str(x, "itemName");
        json_t* v = json_object_get(x, "version");
        it.version = json_is_integer(v) ? std::to_string(json_integer_value(v)) : str(x, "version");
        it.done = str(x, "itemStatus") == "COMPLETE";
        if (!it.id.empty()) out.push_back(it);
    }
    std::stable_sort(out.begin(), out.end(), [](const ListItem& a, const ListItem& b) { return a.done < b.done; });
    return true;
}

bool Amazon::listAdd(const std::string& list, const std::string& text, std::string& err)
{
    Json q(json_pack("{s[{ss ss}]}", "items", "itemType", "KEYWORD", "itemName", text.c_str()));
    long st;
    api("POST", "https://www." + cfg.amazonPage + LISTS + urlEncode(list) + "/items", dump(q.p), st, err);
    return st >= 200 && st < 300;
}

bool Amazon::listCheck(const std::string& list, const ListItem& it, bool done, std::string& err)
{
    Json q(json_pack("{s[{ss ss}{ss ss}] s[]}", "itemAttributesToUpdate", "type", "itemName", "value", it.name.c_str(), "type", "itemStatus", "value", done ? "COMPLETE" : "ACTIVE", "itemAttributesToRemove"));
    long st;
    api("PUT", "https://www." + cfg.amazonPage + LISTS + urlEncode(list) + "/items/" + urlEncode(it.id) + "?version=" + urlEncode(it.version), dump(q.p), st, err);
    return st >= 200 && st < 300;
}

bool Amazon::listDelete(const std::string& list, const ListItem& it, std::string& err)
{
    long st;
    api("DELETE", "https://www." + cfg.amazonPage + LISTS + urlEncode(list) + "/items/" + urlEncode(it.id) + "?version=" + urlEncode(it.version), "", st, err);
    return st >= 200 && st < 300;
}

// ---------------------------------------------------------------- Routines
bool Amazon::routines(std::vector<Routine>& out, std::string& err)
{
    long st;
    Json j(api("GET", "/api/behaviors/v2/automations?limit=200", "", st, err));
    json_t* x;
    LOG("routines: http %ld, %u", st, (unsigned)json_array_size(j.p));
    if (st < 200 || st >= 300) return false;
    out.clear();  // compte sans routine : réponse vide
    size_t i;
    json_array_foreach(j.p, i, x)
    {
        Routine r;
        r.id = str(x, "automationId");
        r.name = str(x, "name");
        json_t* t = json_object_get(json_array_get(json_object_get(x, "triggers"), 0), "payload");
        r.phrase = str(t, "utterance");
        if (r.phrase.empty()) r.phrase = json_string_value(json_array_get(json_object_get(t, "utterances"), 0)) ? json_string_value(json_array_get(json_object_get(t, "utterances"), 0)) : "";
        if (r.name.empty()) r.name = r.phrase.empty() ? "Routine sans nom" : r.phrase;
        r.sequence = dump(json_object_get(x, "sequence"));
        if (!r.id.empty() && json_object_get(x, "sequence")) out.push_back(r);
    }
    return true;
}

static void replaceAll(std::string& s, const std::string& a, const std::string& b)
{
    for (size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += b.size()) s.replace(p, a.size(), b);
}

bool Amazon::runRoutine(const Routine& r, std::string& err)
{
    // Les étapes « sur cet appareil » visent un Echo s'il y en a un, sinon la 3DS.
    Device d;
    d.serial = cfg.deviceSerial;
    d.type = DEVICE_TYPE;
    for (auto& x : devices)
        if (d.customerId.empty() || (x.speaker && x.online)) {
            bool keep = x.speaker && x.online;
            d.customerId = x.customerId;
            if (keep) {
                d = x;
                break;
            }
        }
    std::string seq = r.sequence;
    replaceAll(seq, "ALEXA_CURRENT_DEVICE_TYPE", d.type);
    replaceAll(seq, "ALEXA_CURRENT_DSN", d.serial);
    replaceAll(seq, "ALEXA_CUSTOMER_ID", d.customerId);
    replaceAll(seq, "ALEXA_CURRENT_LOCALE", "fr-FR");
    bool saved = seq.find("\"sequenceId\":\"") != std::string::npos;
    Json q(json_pack("{ss ss ss}", "behaviorId", saved ? r.id.c_str() : "PREVIEW", "sequenceJson", seq.c_str(), "status", "ENABLED"));
    long st;
    api("POST", "/api/behaviors/preview", dump(q.p), st, err);
    LOG("routine: http %ld", st);
    return st >= 200 && st < 300;
}

// ---------------------------------------------------------------- Skills activées
bool Amazon::skills(std::vector<Skill>& out, std::string& err)
{
    long st;
    Json j(api("GET", "https://skills-store." + cfg.amazonPage + "/app/secure/your-skills-page?deviceType=app&ref-suffix=ysa_gw&pfm=A13V1IB3VIYZZH&cor=FR&lang=fr-fr", "", st, err,
               "Accept: application/vnd+amazon.uitoolkit+json;ns=1;fl=0"));
    json_t *products = nullptr, *b, *c;
    size_t i, k;
    json_array_foreach(j.p, i, b) if (str(b, "block") == "data") json_array_foreach(json_object_get(b, "contents"), k, c) if (str(c, "id") == "skillsPageData") products = path(c, {"contents", "products"});
    LOG("skills: http %ld, %d", st, products ? (int)json_array_size(products) : -1);
    if (!json_is_array(products)) {
        if (err.empty()) err = "Amazon n'a pas donné la liste des skills.";
        return false;
    }
    out.clear();
    json_array_foreach(products, i, b)
    {
        Skill s;
        json_t* m = json_object_get(b, "productMetadata");
        s.id = str(m, "skillId");
        s.name = str(b, "title");
        s.asin = str(m, "asin");
        if (s.asin.empty()) s.asin = str(b, "asin");
        if (!s.name.empty()) out.push_back(s);
    }
    std::sort(out.begin(), out.end(), [](const Skill& a, const Skill& b) { return normalizeCommand(a.name) < normalizeCommand(b.name); });
    return true;
}

void Amazon::refreshProfile(bool force)
{
    const long long now = net::serverNow();
    if (!force && !cfg.name.empty() && now && now - cfg.checkedAt < 86400000) return;
    long st;
    std::string e;
    Json me(api("GET", "/api/users/me?platform=ios&version=" APP_VERSION, "", st, e));
    if (cfg.name.empty()) {
        std::string full = str(me.p, "fullName");
        cfg.name = full.substr(0, full.find(' '));  // le prénom suffit
    }
    {
        // Aucune adresse officielle : on lit d'abord les droits musicaux du compte, puis l'en-tête du site Amazon.
        Json b(api("GET", "/api/bootstrap?version=0", "", st, e));
        json_t* can = json_object_get(json_object_get(b.p, "authentication"), "canAccessPrimeMusicContent");
        if (json_is_boolean(can)) cfg.prime = json_is_true(can);
        else {
            const std::string h = api("GET", "https://www." + cfg.amazonPage + "/gp/css/homepage.html", "", st, e, "Accept: text/html");
            if (h.find("nav-prime-1") != std::string::npos) cfg.prime = 1;
            else if (h.find("nav-item-signout") != std::string::npos && h.find("nav-prime") != std::string::npos) cfg.prime = 0;
        }
    }
    LOG("profil: nom %d, prime %d", !cfg.name.empty(), cfg.prime);
    if (now) cfg.checkedAt = now;
    save();
}
