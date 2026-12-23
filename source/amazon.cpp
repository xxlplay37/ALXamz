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
#define CONFIG_FILE DATA_DIR "/config.json"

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

void Amazon::load()
{
    FILE* f = fopen(CONFIG_FILE, "rb");
    if (!f) return;
    std::string s;
    char buf[1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    Json j(s);
    if (!j.p) {
        LOG("config.json illisible");
        return;
    }
    auto get = [&](const char* k, std::string& v) {
        std::string x = str(j.p, k);
        if (!x.empty()) v = x;
    };
    get("refresh_token", cfg.refreshToken);
    get("amazon_page", cfg.amazonPage);
    get("device_serial", cfg.deviceSerial);
    get("last_target", cfg.lastDevice);
    get("stt_key", cfg.sttKey);
    get("stt_url", cfg.sttUrl);
    get("stt_model", cfg.sttModel);
}

bool Amazon::save() const
{
    Json j(json_pack("{ss ss ss ss ss ss ss}", "refresh_token", cfg.refreshToken.c_str(), "amazon_page", cfg.amazonPage.c_str(),
                     "device_serial", cfg.deviceSerial.c_str(), "last_target", cfg.lastDevice.c_str(), "stt_key", cfg.sttKey.c_str(),
                     "stt_url", cfg.sttUrl.c_str(), "stt_model", cfg.sttModel.c_str()));
    if (!j.p) return false;
    // Fichier temporaire puis renommage : une coupure ne fait pas perdre le compte.
    FILE* f = fopen(CONFIG_FILE ".tmp", "wb");
    if (!f) return false;
    std::string s = dump(j.p);
    bool ok = fwrite(s.data(), 1, s.size(), f) == s.size();
    ok = fclose(f) == 0 && ok;
    if (!ok) return false;
    remove(CONFIG_FILE);
    return rename(CONFIG_FILE ".tmp", CONFIG_FILE) == 0;
}

void Amazon::unlink()
{
    cfg.refreshToken.clear();
    cookie_.clear();
    access_.clear();
    csrf_.clear();
    devices.clear();
    save();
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
    if (!save()) LOG("config.json : ecriture impossible");
    return true;
}

bool Amazon::connect(std::string& err)
{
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
    for (const char* p : {"/api/language", "/spa/index.html", "/api/devices-v2/device?cached=false", "/api/strings"}) {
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

std::string Amazon::api(const std::string& method, const std::string& p, const std::string& body, long& status, std::string& err)
{
    net::Request q;
    q.method = method;
    q.url = p[0] == '/' ? base_ + p : p;
    q.body = body;
    q.cookie = cookie_;
    const std::string site = "https://alexa." + cfg.amazonPage;
    q.headers = {UA_API, LANG, "Accept: application/json; charset=utf-8", "Referer: " + site + "/spa/index.html", "Origin: " + site, "csrf: " + csrf_};
    if (method != "GET") q.headers.push_back("Content-Type: application/json; charset=utf-8");
    net::Response r = net::send(q);
    status = r.status;
    if (!r.ok()) err = netError(r, "Alexa");
    if (r.serverTimeMs) sentAtMs_ = method == "POST" ? r.serverTimeMs : sentAtMs_;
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

std::string Amazon::readAnswer(const Device& d, const std::string& command)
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
            return "";
        }
        p += mark.size();
        privacyCsrf_ = html.substr(p, html.find('"', p) - p);
    }
    for (int attempt = 0; attempt < 4; attempt++) {
        platform::sleepMs(2500);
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
            return "";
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
            if (!trim(answer).empty() && (sameDevice || normalizeCommand(asked) == command)) {
                LOG("historique: reponse trouvee (essai %d, meme phrase=%d)", attempt + 1, normalizeCommand(asked) == command);
                return trim(answer);
            }
        }
    }
    LOG("historique: rien trouve");
    return "";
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
    if (r.serverTimeMs) sentAtMs_ = r.serverTimeMs;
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
