#include "avs.h"
#include "log.h"
#include "net.h"
#include "platform.h"
#include "util.h"

#include <cstdlib>
#include <cstring>
#include <curl/curl.h>
#include <cstdio>
#include <functional>
#include <jansson.h>
#include <map>
#include <strings.h>

namespace avs {
static CURLM* s_multi = nullptr;
static std::string s_server;       // serveur qui a accepté le jeton
static bool s_synced = false, s_caps = false;
static std::vector<Alert>* s_alerts = nullptr;  // valables pendant ask()
static int* s_volume = nullptr;
static std::string s_ptoken, s_pstate = "IDLE";  // état du lecteur
static long long s_poffset = 0;
// Question posée par Alexa (skill, « pour combien de temps ? ») : la réponse doit lui renvoyer le même « initiator », sinon la conversation repart de zéro.
static bool s_expecting = false;
static long long s_expectAt = 0;
static std::string s_initiator, s_speech;  // s_initiator : JSON ou vide ; s_speech : dernière phrase d'Alexa
static long long s_serverMs = 0, s_serverAt = 0;  // heure du serveur, et moment où on l'a lue

struct Stream {
    CURL* h = nullptr;
    curl_slist* hdr = nullptr;
    std::string body, in, boundary;
    size_t pos = 0;
    long status = 0;
    bool done = false;
    CURLcode rc = CURLE_OK;
};

static size_t onData(char* p, size_t s, size_t n, void* u)
{
    std::string& b = ((Stream*)u)->in;
    if (b.size() + s * n > 8 * 1024 * 1024) return 0;
    b.append(p, s * n);
    return s * n;
}

static size_t onHead(char* p, size_t s, size_t n, void* u)
{
    Stream& st = *(Stream*)u;
    std::string h(p, s * n);
    if (h.compare(0, 5, "HTTP/") == 0) {
        size_t sp = h.find(' ');
        st.status = sp == std::string::npos ? 0 : atol(h.c_str() + sp);
    } else if (strncasecmp(h.c_str(), "date:", 5) == 0) {
        time_t t = curl_getdate(h.c_str() + 5, nullptr);
        if (t > 0) {
            s_serverMs = (long long)t * 1000;
            s_serverAt = platform::nowMs();
        }
    } else if (strncasecmp(h.c_str(), "content-type:", 13) == 0) {
        size_t b = h.find("boundary=");
        if (b != std::string::npos) {
            st.boundary = trim(h.substr(b + 9, h.find(';', b) - b - 9));
            if (st.boundary.size() > 1 && st.boundary[0] == '"') st.boundary = st.boundary.substr(1, st.boundary.rfind('"') - 1);
        }
    }
    return s * n;
}

static void start(Stream& st, const std::string& url, const std::string& token, bool post)
{
    std::string real = url;
#ifdef HOST_TEST
    real = "http://127.0.0.1:9999/" + url.substr(8);
#endif
    st.h = curl_easy_init();
    st.hdr = curl_slist_append(nullptr, ("Authorization: Bearer " + token).c_str());
    if (post) {
        st.hdr = curl_slist_append(st.hdr, "Content-Type: multipart/form-data; boundary=Alexa3dsLimite");
        st.hdr = curl_slist_append(st.hdr, "Expect:");
        curl_easy_setopt(st.h, CURLOPT_POST, 1L);
        curl_easy_setopt(st.h, CURLOPT_POSTFIELDSIZE, (long)st.body.size());
        curl_easy_setopt(st.h, CURLOPT_POSTFIELDS, st.body.data());
    }
    curl_easy_setopt(st.h, CURLOPT_URL, real.c_str());
    curl_easy_setopt(st.h, CURLOPT_HTTPHEADER, st.hdr);
    curl_easy_setopt(st.h, CURLOPT_USERAGENT, "okhttp/4.3.2-SNAPSHOT");
    curl_easy_setopt(st.h, CURLOPT_WRITEFUNCTION, onData);
    curl_easy_setopt(st.h, CURLOPT_WRITEDATA, &st);
    curl_easy_setopt(st.h, CURLOPT_HEADERFUNCTION, onHead);
    curl_easy_setopt(st.h, CURLOPT_HEADERDATA, &st);
    curl_easy_setopt(st.h, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_2TLS);
#ifndef HOST_TEST
    curl_easy_setopt(st.h, CURLOPT_PIPEWAIT, 1L);  // tout passe par la même connexion HTTP/2
    curl_easy_setopt(st.h, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(st.h, CURLOPT_CAINFO, CA_FILE);
#endif
    curl_easy_setopt(st.h, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(st.h, CURLOPT_TIMEOUT, post ? 60L : 0L);
    curl_easy_setopt(st.h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(st.h, CURLOPT_PRIVATE, (char*)&st);
    curl_multi_add_handle(s_multi, st.h);
}

static void stop(Stream& st)
{
    if (!st.h) return;
    curl_multi_remove_handle(s_multi, st.h);
    curl_easy_cleanup(st.h);
    curl_slist_free_all(st.hdr);
    st.h = nullptr;
    st.hdr = nullptr;
}

// Fait avancer les échanges jusqu'à ce que `until` soit vrai, ou la fin du délai.
static bool pump(int ms, const std::function<bool()>& until)
{
    const long long end = platform::nowMs() + ms;
    for (;;) {
        int run = 0, left = 0;
        curl_multi_perform(s_multi, &run);
        while (CURLMsg* m = curl_multi_info_read(s_multi, &left)) {
            if (m->msg != CURLMSG_DONE) continue;
            char* priv = nullptr;
            CURLcode rc = m->data.result;
            curl_easy_getinfo(m->easy_handle, CURLINFO_PRIVATE, &priv);
            ((Stream*)priv)->done = true;
            ((Stream*)priv)->rc = rc;
        }
        if (until()) return true;
        if (platform::nowMs() >= end) return false;
        curl_multi_poll(s_multi, nullptr, 0, 50, nullptr);
    }
}

// Morceaux complets reçus sur un flux multipart (en-têtes, contenu).
static void parts(Stream& st, const std::function<void(const std::string&, const std::string&)>& f)
{
    if (st.boundary.empty()) return;
    const std::string sep = "--" + st.boundary;
    for (;;) {
        size_t a = st.in.find(sep, st.pos);
        if (a == std::string::npos) return;
        size_t b = st.in.find("\r\n" + sep, a + sep.size());
        if (b == std::string::npos) {  // morceau pas encore complet : on oublie ce qui est déjà lu
            if (a > 65536) {
                st.in.erase(0, a);
                st.pos = 0;
            }
            return;
        }
        size_t h = st.in.find("\r\n\r\n", a);
        if (h != std::string::npos && h < b) f(st.in.substr(a + sep.size(), h - a - sep.size()), st.in.substr(h + 4, b - h - 4));
        st.pos = b + 2;
    }
}

static std::string jstr(const json_t* o, const char* k)
{
    const char* s = json_string_value(json_object_get(o, k));
    return s ? s : "";
}

std::string captionText(const std::string& vtt)
{
    std::string out;
    size_t p = 0;
    while (p < vtt.size()) {
        size_t e = vtt.find('\n', p);
        if (e == std::string::npos) e = vtt.size();
        std::string l = trim(vtt.substr(p, e - p));
        p = e + 1;
        if (l.empty() || l.compare(0, 6, "WEBVTT") == 0 || l.find("-->") != std::string::npos || l.find_first_not_of("0123456789") == std::string::npos) continue;
        out += (out.empty() ? "" : " ") + l;
    }
    return out;
}

static std::string newId()
{
    std::string r = randomBytes(16);
    std::string h = toHex((const unsigned char*)r.data(), r.size(), false);
    return h.size() < 32 ? h : h.substr(0, 8) + "-" + h.substr(8, 4) + "-4" + h.substr(13, 3) + "-a" + h.substr(17, 3) + "-" + h.substr(20);
}

static std::string eventBody(const char* ns, const char* name, json_t* payload, const std::string& audio)
{
    std::string id = newId(), dialog = newId();
    json_t *all = json_array(), *active = json_array();
    for (auto& a : *s_alerts) {
        json_t* o = json_pack("{ss ss ss}", "token", a.token.c_str(), "type", a.type.c_str(), "scheduledTime", a.when.c_str());
        json_array_append(all, o);
        if (a.dueMs <= platform::nowMs()) json_array_append(active, o);
        json_decref(o);
    }
    json_t* j = json_pack(
        "{s[{s{ss ss} s{ss si ss}} {s{ss ss} s{si sb}} {s{ss ss} s{ss sI ss}} {s{ss ss} s{so so}}] s{s{ss ss ss ss} so}}", "context",
        "header", "namespace", "SpeechSynthesizer", "name", "SpeechState", "payload", "token", s_speech.c_str(), "offsetInMilliseconds", 0, "playerActivity", "FINISHED",
        "header", "namespace", "Speaker", "name", "VolumeState", "payload", "volume", *s_volume, "muted", 0,
        "header", "namespace", "AudioPlayer", "name", "PlaybackState", "payload", "token", s_ptoken.c_str(), "offsetInMilliseconds", (json_int_t)s_poffset, "playerActivity", s_pstate.c_str(),
        "header", "namespace", "Alerts", "name", "AlertsState", "payload", "allAlerts", all, "activeAlerts", active,
        "event", "header", "namespace", ns, "name", name, "messageId", id.c_str(), "dialogRequestId", dialog.c_str(), "payload", payload);
    char* s = j ? json_dumps(j, JSON_COMPACT) : nullptr;
    std::string b = "--Alexa3dsLimite\r\nContent-Disposition: form-data; name=\"metadata\"\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n";
    b += s ? s : "";
    free(s);
    json_decref(j);
    if (!audio.empty())
        b += "\r\n--Alexa3dsLimite\r\nContent-Disposition: form-data; name=\"audio\"\r\nContent-Type: application/octet-stream\r\n\r\n" + audio;
    return b + "\r\n--Alexa3dsLimite--\r\n";
}

struct Collected {
    std::map<std::string, std::string> audio;  // Content-ID -> mp3
    std::vector<std::string> speak;            // cid dans l'ordre
    std::string caption, card, exception, initiator, speech;
    std::vector<std::pair<const char*, std::string>> acks;  // événements à confirmer : nom, jeton
    bool any = false, expect = false, alerts = false, completed = false;
    Reply r;  // cartes et musique
    long long last = 0;
    bool complete() const
    {
        if (speak.empty()) return false;
        for (auto& c : speak)
            if (!audio.count(c)) return false;
        return true;
    }
};

// Heure d'Amazon : le service vocal ne l'envoie pas toujours, on prend alors celle des autres requêtes.
long long serverNow() { return s_serverMs ? s_serverMs + platform::nowMs() - s_serverAt : net::serverNow(); }

static void dropAlert(const std::string& token)
{
    for (size_t i = s_alerts->size(); i-- > 0;)
        if ((*s_alerts)[i].token == token) s_alerts->erase(s_alerts->begin() + i);
}

// Adresse de la plus grande image utile (640 px au plus si possible) dans une « ImageStructure ».
static std::string imageUrl(const json_t* o)
{
    std::string best;
    double bw = -1;
    size_t i;
    json_t* s;
    json_array_foreach(json_object_get(o, "sources"), i, s)
    {
        std::string u = jstr(s, "darkBackgroundUrl");
        if (u.empty()) u = jstr(s, "url");
        double w = json_number_value(json_object_get(s, "widthPixels"));
        if (!u.empty() && (best.empty() || (w <= 640 && w > bw) || (bw > 640 && w < bw))) {
            best = u;
            bw = w;
        }
    }
    return best;
}

// Première image trouvée n'importe où dans le message (hors logos), si le champ habituel est absent.
static std::string anyImage(json_t* o, int depth = 0)
{
    if (depth > 6) return "";
    std::string u = imageUrl(o);
    if (!u.empty()) return u;
    const char* k;
    json_t* v;
    size_t i;
    if (json_is_object(o)) {
        json_object_foreach(o, k, v) if (strcmp(k, "skillIcon") && strcmp(k, "logo") && !(u = anyImage(v, depth + 1)).empty()) return u;
    } else if (json_is_array(o)) {
        json_array_foreach(o, i, v) if (!(u = anyImage(v, depth + 1)).empty()) return u;
    }
    return "";
}

// Une valeur peut être un texte, un nombre ou un objet { "value": ... } selon les versions.
static std::string value(const json_t* o, const char* k)
{
    json_t* v = json_object_get(o, k);
    if (json_is_object(v)) v = json_object_get(v, "value");
    if (json_is_string(v)) return json_string_value(v);
    if (json_is_number(v)) return std::to_string((int)json_number_value(v));
    return "";
}

static void readCard(json_t* pl, Card& c)
{
    c = Card();
    std::string type = jstr(pl, "type");
    json_t* t = json_object_get(pl, "title");
    c.title = json_is_string(t) ? json_string_value(t) : jstr(t, "mainTitle");
    c.sub = jstr(t, "subTitle");
    c.body = jstr(pl, "textField");
    size_t i;
    json_t* x;
    if (type == "WeatherTemplate") {
        c.kind = Card::Weather;
        c.now = value(pl, "currentWeather");
        c.high = value(pl, "highTemperature");
        c.low = value(pl, "lowTemperature");
        if (c.body.empty()) c.body = jstr(pl, "description");
        c.image = imageUrl(json_object_get(pl, "currentWeatherIcon"));
        json_array_foreach(json_object_get(pl, "weatherForecast"), i, x)
        {
            Card::Day d;
            d.name = jstr(x, "day");
            d.high = value(x, "highTemperature");
            d.low = value(x, "lowTemperature");
            d.image = imageUrl(json_object_get(x, "image"));
            if (c.days.size() < 5) c.days.push_back(d);
        }
    } else {
        json_array_foreach(json_object_get(pl, "listItems"), i, x) if (c.rows.size() < 40) c.rows.push_back({jstr(x, "leftTextField"), jstr(x, "rightTextField")});
        c.kind = c.rows.empty() ? Card::Text : Card::List;
        c.image = imageUrl(json_object_get(pl, "image"));
        if (c.image.empty()) c.image = anyImage(pl);
    }
    LOG("avs: carte %s, image %d, %u lignes", type.c_str(), !c.image.empty(), (unsigned)c.rows.size());
}

static void readPlayer(json_t* pl, NowPlaying& p)
{
    json_t* c = json_object_get(pl, "content");
    p.title = jstr(c, "title");
    p.sub = jstr(c, "titleSubtext1");
    std::string more = jstr(c, "titleSubtext2");
    if (p.sub.empty()) p.sub = more;
    else if (!more.empty()) p.sub += " - " + more;
    if (p.title.empty()) p.title = jstr(c, "header");
    p.provider = jstr(json_object_get(c, "provider"), "name");
    p.image = imageUrl(json_object_get(c, "art"));
    p.lengthMs = (long long)json_number_value(json_object_get(c, "mediaLengthInMilliseconds"));
    p.any = !p.title.empty();
}

// Messages destinés aux applications Alexa : morceau en cours, changement de minuteur...
static void appMessage(Collected& c, json_t* pl)
{
    size_t i;
    json_t* u;
    json_array_foreach(json_object_get(pl, "renderingUpdates"), i, u)
    {
        std::string meta = jstr(u, "resourceMetadata");
        json_t* m = json_loads(meta.c_str(), 0, nullptr);
        std::string cmd = jstr(m, "command");
        json_t* body = json_object_get(m, "payload");
        json_t* inner = json_is_string(body) ? json_loads(json_string_value(body), 0, nullptr) : json_incref(body);
        LOG("avs: message %s", cmd.c_str());
        if (cmd == "PUSH_NOTIFICATION_CHANGE") c.r.checkTimers = c.any = true;
        if (cmd == "NotifyNowPlayingUpdated") {
            json_t* n = json_object_get(json_object_get(json_object_get(inner, "update"), "update"), "nowPlayingData");
            json_t *t = json_object_get(n, "infoText"), *art = json_object_get(n, "mainArt");
            NowPlaying p;
            p.title = jstr(t, "title");
            p.sub = jstr(t, "subText1");
            std::string album = jstr(t, "subText2");
            if (!album.empty()) p.sub += (p.sub.empty() ? "" : " - ") + album;
            for (const char* k : {"mediumUrl", "largeUrl", "url", "fullUrl", "smallUrl"})
                if (p.image.empty()) p.image = jstr(art, k);
            p.lengthMs = (long long)json_number_value(json_object_get(json_object_get(n, "progress"), "mediaLength"));
            p.any = !p.title.empty();
            if (p.any) {
                c.r.playing = p;
                c.any = true;
            }
        }
        json_decref(inner);
        json_decref(m);
    }
}

static void onPart(Collected& c, const std::string& head, const std::string& data)
{
    c.last = platform::nowMs();
    if (head.find("application/json") == std::string::npos) {
        std::string low = head;
        for (char& ch : low)
            if (ch >= 'A' && ch <= 'Z') ch += 32;
        size_t p = low.find("content-id:");
        if (p == std::string::npos) return;
        std::string id = trim(head.substr(p + 11, head.find("\r\n", p) - p - 11));
        if (id.size() > 2 && id[0] == '<') id = id.substr(1, id.size() - 2);
        c.audio[id] = data;
        return;
    }
    json_t* j = json_loadb(data.data(), data.size(), 0, nullptr);
    json_t* d = json_object_get(j, "directive");
    json_t *h = json_object_get(d ? d : j, "header"), *pl = json_object_get(d ? d : j, "payload");
    std::string ns = jstr(h, "namespace"), name = jstr(h, "name");
    LOG("avs: directive %s.%s", ns.c_str(), name.c_str());
    if (json_object_get(pl, "renderingUpdates")) appMessage(c, pl);
    if (name == "Exception") {
        c.exception = jstr(pl, "code") + " " + jstr(pl, "description");
    } else if (ns == "SpeechSynthesizer" && name == "Speak") {
        std::string url = jstr(pl, "url");
        c.speech = jstr(pl, "token");
        if (url.compare(0, 4, "cid:") == 0) c.speak.push_back(url.substr(4));
        std::string t = captionText(jstr(json_object_get(pl, "caption"), "content"));
        if (!t.empty()) c.caption += (c.caption.empty() ? "" : " ") + t;
        c.any = true;
    } else if (ns == "SpeechRecognizer" && name == "ExpectSpeech") {
        c.expect = c.any = true;
        json_t* who = json_object_get(pl, "initiator");
        char* raw = who ? json_dumps(who, JSON_COMPACT | JSON_ENCODE_ANY) : nullptr;
        c.initiator = raw ? raw : "";
        free(raw);
        LOG("avs: Alexa attend une reponse, initiator %d", !c.initiator.empty());
    } else if (ns == "Alerts" && name == "SetAlert") {
        c.alerts = true;
        Alert a;
        a.token = jstr(pl, "token");
        a.type = jstr(pl, "type");
        a.when = jstr(pl, "scheduledTime");
        long long at = isoToMs(a.when);
        dropAlert(a.token);
        const long long server = serverNow();
        if (at && server) {
            a.dueMs = at - server + platform::nowMs();
            a.totalMs = a.dueMs - platform::nowMs();
            s_alerts->push_back(a);
        }
        LOG("avs: minuteur recu, type %s, dans %lld s%s", a.type.c_str(), a.totalMs / 1000, at && server ? "" : " (date illisible)");
        c.acks.push_back({at && server ? "SetAlertSucceeded" : "SetAlertFailed", a.token});
        c.any = true;
    } else if (ns == "Alerts" && name == "DeleteAlert") {
        c.alerts = true;
        dropAlert(jstr(pl, "token"));
        c.acks.push_back({"DeleteAlertSucceeded", jstr(pl, "token")});
        c.any = true;
    } else if (ns == "Alerts" && name == "DeleteAlerts") {
        c.alerts = true;
        size_t i;
        json_t* t;
        json_array_foreach(json_object_get(pl, "tokens"), i, t) if (json_string_value(t)) dropAlert(json_string_value(t));
        c.any = true;
    } else if (ns == "Speaker" && (name == "SetVolume" || name == "AdjustVolume")) {
        int v = (int)json_number_value(json_object_get(pl, "volume")) + (name == "AdjustVolume" ? *s_volume : 0);
        *s_volume = v < 0 ? 0 : v > 100 ? 100 : v;
        c.any = true;
    } else if (ns == "AudioPlayer" && name == "Play") {
        json_t* st = json_object_get(json_object_get(pl, "audioItem"), "stream");
        Play p;
        p.url = jstr(st, "url");
        p.token = jstr(st, "token");
        p.offsetMs = (long long)json_number_value(json_object_get(st, "offsetInMilliseconds"));
        std::string b = jstr(pl, "playBehavior");
        p.enqueue = b == "ENQUEUE" || b == "REPLACE_ENQUEUED";
        p.replaceQueue = b == "REPLACE_ENQUEUED";
        LOG("avs: musique, %s, adresse %.24s..., format %s", b.c_str(), p.url.c_str(), jstr(st, "streamFormat").c_str());
        if (!p.url.empty()) c.r.plays.push_back(p);
        json_t* md = json_object_get(json_object_get(pl, "audioItem"), "metadata");  // certaines skills donnent titre et pochette ici
        if (!c.r.playing.any && !jstr(md, "title").empty()) {
            c.r.playing.title = jstr(md, "title");
            c.r.playing.sub = jstr(md, "subtitle");
            c.r.playing.image = imageUrl(json_object_get(md, "art"));
            c.r.playing.any = true;
        }
        c.any = true;
    } else if (ns == "AudioPlayer" && name == "Stop") {
        c.r.stopMusic = c.any = true;
    } else if (ns == "AudioPlayer" && name == "ClearQueue") {
        c.r.clearQueue = true;
        if (jstr(pl, "clearBehavior") == "CLEAR_ALL") c.r.stopMusic = true;
        c.any = true;
    } else if (ns == "TemplateRuntime" && name == "RenderPlayerInfo") {
        readPlayer(pl, c.r.playing);
    } else if (ns == "TemplateRuntime" && name == "RenderTemplate") {
        readCard(pl, c.r.card);
        if (c.card.empty()) c.card = c.r.card.body;
        c.any = true;
    } else if (name == "RequestProcessingCompleted") {
        c.completed = true;
    } else if (!ns.empty() && ns != "System") {
        for (const char* k : {"textField", "text", "content"})
            if (c.card.empty()) c.card = jstr(pl, k);
        // Directives sans contenu pour l'utilisateur : elles ne comptent pas comme une réponse.
        if (name != "StopCapture" && name != "SetEndOfSpeechOffset" && name != "RequestProcessingStarted" && name != "RequestProcessingCompleted") c.any = true;
    }
    json_decref(j);
}

static std::string readFile(const char* path)
{
    std::string s;
    char b[1024];
    size_t n;
    if (FILE* f = fopen(path, "rb")) {
        while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
        fclose(f);
    }
    return s;
}

// Envoie un événement ; `c` reçoit ce qui arrive en réponse et sur le canal descendant.
static long sendEvent(const std::string& token, Stream& down, std::string body, Collected* c, int waitMs = 12000)
{
    Stream ev;
    ev.body = std::move(body);
    start(ev, "https://" + s_server + "/v20160207/events", token, true);
    auto collect = [&]() {
        if (!c) return;
        auto f = [&](const std::string& h, const std::string& d) { onPart(*c, h, d); };
        parts(ev, f);
        parts(down, f);
    };
    pump(40000, [&]() { collect(); return ev.done; });
    long st = ev.rc == CURLE_OK ? ev.status : 0;
    LOG("avs: evenement -> %ld %s", st, ev.rc == CURLE_OK ? "" : curl_easy_strerror(ev.rc));
    if (st >= 400) {
        LOG("avs: %.300s", ev.in.c_str());
        if (c && c->exception.empty()) c->exception = "HTTP " + std::to_string(st);
    }
    // La réponse peut arriver juste après, sur le canal descendant.
    if (c && st >= 200 && st < 300)
        pump(waitMs, [&]() {
            collect();
            long long quiet = platform::nowMs() - c->last;
            return !c->exception.empty() || down.done || (c->complete() && quiet > (c->completed ? 400 : 1200)) || (c->any && c->speak.empty() && quiet > (c->completed ? 1500 : 4000)) || (c->completed && !c->any && quiet > 1500);
        });
    stop(ev);
    return st;
}

// Le canal descendant reste ouvert entre deux demandes : Alexa y envoie les minuteurs et les alarmes, parfois après sa phrase.
static Stream s_down;
static std::string s_downToken;
static long long s_used = 0, s_seenAt = 0;  // dernière demande ; dernier passage dans idle()

static void hangUp(const char* why)
{
    if (s_down.h) LOG("avs: connexion fermee (%s), canal %ld", why, s_down.status);
    if (s_multi) {
        stop(s_down);
        curl_multi_cleanup(s_multi);  // ferme aussi la connexion, peut-être morte
    }
    s_multi = nullptr;
    s_down = Stream();
}

static bool openDown(Stream& down, Amazon& az, const std::string& token, std::string& err)
{
    std::vector<std::string> hosts;
    if (!s_server.empty()) hosts.push_back(s_server);
    else {
        const std::string& p = az.cfg.amazonPage;
        const char* r = p == "amazon.com" || p == "amazon.ca" || p == "amazon.com.mx" || p == "amazon.com.br" ? "na"
                        : p == "amazon.co.jp" || p == "amazon.com.au" || p == "amazon.in" ? "fe" : "eu";
        hosts = {std::string("bob-dispatch-prod-") + r + ".amazon.com", std::string("alexa.") + r + ".gateway.devices.a2z.com"};
    }
    for (auto& h : hosts) {
        down = Stream();
        start(down, "https://" + h + "/v20160207/directives", token, false);
        pump(15000, [&]() { return down.done || down.status >= 200; });
        long ver = 0;
        curl_easy_getinfo(down.h, CURLINFO_HTTP_VERSION, &ver);
        LOG("avs: canal %s -> %ld (HTTP/%s) %s", h.c_str(), down.status, ver == CURL_HTTP_VERSION_2_0 ? "2" : "1.1", down.rc == CURLE_OK ? "" : curl_easy_strerror(down.rc));
        if (down.status == 200) {
            if (s_server != h) s_synced = false;
            s_server = h;
            return true;
        }
        err = down.status ? "HTTP " + std::to_string(down.status) : "pas de connexion";
        stop(down);
    }
    s_server.clear();
    return false;
}

// Ouvre le canal et présente la console à Alexa (une seule fois par connexion).
static bool openSession(Amazon& az, std::string& token, std::string& err)
{
    Stream& down = s_down;
    s_used = s_seenAt = platform::nowMs();
    if (s_multi) pump(0, []() { return false; });
    if (s_down.h && !s_down.done && !(token = az.accessToken(false, err)).empty() && token == s_downToken) return true;
    if (s_down.h) stop(s_down);
    if (!s_multi) {
        s_multi = curl_multi_init();
        curl_multi_setopt(s_multi, CURLMOPT_PIPELINING, (long)CURLPIPE_MULTIPLEX);
    }
    bool open = false;
    for (int attempt = 0; attempt < 2 && !open; attempt++) {
        token = az.accessToken(attempt > 0, err);  // 2e essai : jeton neuf
        if (token.empty()) return false;
        if (!s_caps) {
            // De la plus riche à celle qui marchait déjà : sous-titres de la voix (1.3) et cartes illustrées.
            const std::string base = readFile(CAPS_FILE), voice = "{\"version\":\"1.0\",\"interface\":\"SpeechSynthesizer\"", mark = "\"capabilities\":[";
            for (int v = 3; v >= 0 && !s_caps; v--) {
                std::string j = base;
                size_t p = j.find(voice);
                if ((v & 1) && p != std::string::npos) j.replace(p, voice.size(), "{\"version\":\"1.3\",\"interface\":\"SpeechSynthesizer\"");
                p = j.find(mark);
                if ((v & 2) && p != std::string::npos) j.insert(p + mark.size(), "{\"type\":\"AlexaInterface\",\"interface\":\"TemplateRuntime\",\"version\":\"1.0\"},");
                s_caps = az.declareCapabilities(token, j);
                LOG("avs: sous-titres %d, cartes %d : %s", v & 1, v >> 1, s_caps ? "accepte" : "refuse");
            }
        }
        open = openDown(down, az, token, err);
        s_downToken = open ? token : "";
    }
    if (!open) return false;
    if (!s_synced) {
        long st = sendEvent(token, down, eventBody("System", "SynchronizeState", json_object(), ""), nullptr);
        sendEvent(token, down, eventBody("Settings", "SettingsUpdated", json_pack("{s[{ss ss}]}", "settings", "key", "locale", "value", "fr-FR"), ""), nullptr);
        s_synced = st >= 200 && st < 300;
    }
    return true;
}

static void finish(Collected& c, Stream& down, const std::string& token, Reply& out, std::string& err)
{
    for (auto& a : c.acks) sendEvent(token, down, eventBody("Alerts", a.first, json_pack("{ss}", "token", a.second.c_str()), ""), nullptr);
    out = c.r;
    out.alerts = c.alerts;
    int n = 0;
    for (auto& p : out.plays)
        if (p.url.compare(0, 4, "cid:") == 0) {  // le son est joint au message : on passe par la carte SD
            std::string path = std::string(DATA_DIR "/son") + std::to_string(n++ % 4) + ".bin", id = p.url.substr(4);
            FILE* f = c.audio.count(id) ? fopen(path.c_str(), "wb") : nullptr;
            if (!f) continue;
            fwrite(c.audio[id].data(), 1, c.audio[id].size(), f);
            fclose(f);
            p.url = path;
        }
    for (auto& id : c.speak)
        if (c.audio.count(id)) out.mp3.push_back(c.audio[id]);
    out.text = !c.caption.empty() ? c.caption : c.card;
    out.expectSpeech = c.expect;
    out.speech = c.speech;
    if (!c.speech.empty()) s_speech = c.speech;
    if (c.expect) {
        s_expecting = true;
        s_expectAt = platform::nowMs();
        s_initiator = c.initiator;
    }
    // « stop » : Alexa traite la demande sans rien répondre, ce n'est pas une erreur.
    out.silent = c.completed && !c.any && c.exception.empty();
    out.understood = c.any || (c.completed && c.exception.empty());
    LOG("avs: %u voix, texte %u octets, morceaux %u, carte %d, exception '%s'", (unsigned)out.mp3.size(), (unsigned)out.text.size(), (unsigned)out.plays.size(), out.card.kind, c.exception.c_str());
    if (!out.understood) err = c.exception.empty() ? "Alexa n'a rien répondu" : c.exception;
}

void setPlayer(const std::string& token, long long offsetMs, const std::string& activity)
{
    s_ptoken = token;
    s_poffset = offsetMs;
    s_pstate = activity;
}

bool event(Amazon& az, const std::string& ns, const std::string& name, const std::string& payload, std::vector<Alert>& alerts, int& volume, Reply& out, std::string& err)
{
    s_alerts = &alerts;
    s_volume = &volume;
    std::string token;
    if (!openSession(az, token, err)) return false;
    Stream& down = s_down;
    Collected c;
    json_t* p = json_loads(payload.c_str(), 0, nullptr);
    // Seuls ces événements appellent un nouveau morceau : on n'attend pas pour les autres.
    bool wait = name == "PlaybackNearlyFinished" || name == "PlaybackFinished" || name == "ExpectSpeechTimedOut" || ns == "PlaybackController";
    if (name == "ExpectSpeechTimedOut") s_expecting = false;
    long st = sendEvent(token, down, eventBody(ns.c_str(), name.c_str(), p ? p : json_object(), ""), &c, wait ? 6000 : 300);
    finish(c, down, token, out, err);
    return st >= 200 && st < 300;
}

bool ask(Amazon& az, const std::string& text, const std::string& pcm, std::vector<Alert>& alerts, int& volume, Reply& out, std::string& err)
{
    s_alerts = &alerts;
    s_volume = &volume;
    std::string token;
    if (!openSession(az, token, err)) return false;
    Stream& down = s_down;
    Collected c;
    if (!pcm.empty()) {
        if (platform::nowMs() - s_expectAt > 180000) s_expecting = false;  // question trop ancienne
        json_t* p = json_pack("{ss ss}", "profile", "CLOSE_TALK", "format", "AUDIO_L16_RATE_16000_CHANNELS_1");
        if (!s_expecting) json_object_set_new(p, "initiator", json_pack("{ss s{}}", "type", "PRESS_AND_HOLD", "payload"));
        else if (!s_initiator.empty()) json_object_set_new(p, "initiator", json_loads(s_initiator.c_str(), JSON_DECODE_ANY, nullptr));
        LOG("avs: %s", s_expecting ? "suite de la conversation" : "nouvelle demande");
        s_expecting = false;
        std::string body = eventBody("SpeechRecognizer", "Recognize", p, pcm);
        if (sendEvent(token, down, body, &c) == 0) {  // connexion morte : une seule nouvelle tentative, sur une connexion neuve
            hangUp("connexion morte");
            if (!openSession(az, token, err)) return false;
            sendEvent(token, down, body, &c);
        }
    } else {
        s_expecting = false;
        // Forme non documentée : on essaie les variantes connues, puis on garde celle qui marche.
        static const struct { const char *ns, *key; } V[] = {{"Text", "textMessage"}, {"Alexa.Input.Text", "text"}, {"Alexa.Input.Text", "textMessage"}};
        for (int i = 0; i < 3; i++) {
            if (az.cfg.textVariant >= 0 && i != az.cfg.textVariant) continue;
            c = Collected();
            LOG("avs: texte, variante %d", i);
            std::string body = eventBody(V[i].ns, "TextMessage", json_pack("{ss}", V[i].key, text.c_str()), "");
            if (sendEvent(token, down, body, &c) == 0) {
                hangUp("connexion morte");
                if (!openSession(az, token, err)) return false;
                sendEvent(token, down, body, &c);
            }
            if (c.any || (c.completed && c.exception.empty())) {  // acceptée, même sans réponse : ne surtout pas renvoyer la commande
                if (az.cfg.textVariant != i) {
                    az.cfg.textVariant = i;
                    az.save();
                }
                break;
            }
        }
    }
    finish(c, down, token, out, err);
    if (!out.understood && pcm.empty()) az.cfg.textVariant = -1;  // la prochaine commande réessaiera toutes les formes
    if (!out.understood) hangUp("sans reponse");  // la prochaine demande repartira d'une connexion neuve
    return out.understood;
}

bool idle(Amazon& az, std::vector<Alert>& alerts, int& volume, Reply& out)
{
    (void)az;
    long long now = platform::nowMs(), gap = now - s_seenAt;
    s_seenAt = now;
    if (!s_multi || !s_down.h) return false;
    if (gap > 10000 || now - s_used > 280000) {  // console mise en veille, ou plus rien depuis presque 5 min : on raccroche
        hangUp("inactivite");
        return false;
    }
    s_alerts = &alerts;
    s_volume = &volume;
    pump(0, []() { return false; });
    Collected c;
    parts(s_down, [&](const std::string& h, const std::string& d) { onPart(c, h, d); });
    if (!c.any) {
        if (s_down.done) hangUp("fermee par Amazon");
        return false;
    }
    std::string err;
    finish(c, s_down, s_downToken, out, err);
    return true;
}

void shutdown()
{
    hangUp("arret");
    s_server.clear();
    s_synced = s_caps = s_expecting = false;
    s_speech.clear();
}
} // namespace avs
