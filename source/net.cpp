#include "net.h"
#include "log.h"
#include "platform.h"
#include <curl/curl.h>
#include <strings.h>

namespace net {
static long long s_date = 0, s_dateAt = 0;
long long serverNow() { return s_date ? s_date + platform::nowMs() - s_dateAt : 0; }
static CURL* s_curl = nullptr;  // celui du thread réseau ; les connexions restent ouvertes entre deux requêtes
void* newClient() { return curl_easy_init(); }
void freeClient(void* c) { if (c) curl_easy_cleanup((CURL*)c); }
constexpr size_t MAX_BODY = 6 * 1024 * 1024;

static size_t onBody(char* p, size_t s, size_t n, void* u)
{
    std::string& b = ((Response*)u)->body;
    if (b.size() + s * n > MAX_BODY) return 0;
    b.append(p, s * n);
    return s * n;
}

static size_t onHeader(char* p, size_t s, size_t n, void* u)
{
    Response& r = *(Response*)u;
    std::string h(p, s * n);
    if (strncasecmp(h.c_str(), "set-cookie:", 11) == 0) {
        size_t b = h.find_first_not_of(' ', 11), eq = h.find('=', 11);
        if (b != std::string::npos && eq != std::string::npos) {
            size_t e = h.find_first_of(";\r\n", eq);
            r.cookies.push_back({h.substr(b, eq - b), h.substr(eq + 1, e - eq - 1)});
        }
    } else if (strncasecmp(h.c_str(), "date:", 5) == 0) {
        time_t t = curl_getdate(h.c_str() + 5, nullptr);
        if (t > 0) {
            r.serverTimeMs = s_date = (long long)t * 1000;
            s_dateAt = platform::nowMs();
        }
    }
    return s * n;
}

bool init()
{
    curl_global_init(CURL_GLOBAL_DEFAULT);
    s_curl = curl_easy_init();
    return s_curl != nullptr;
}

void shutdown()
{
    if (s_curl) curl_easy_cleanup(s_curl);
    s_curl = nullptr;
    curl_global_cleanup();
}

// Ce qui précède le « ? » : les paramètres peuvent contenir des données privées.
static std::string logUrl(const std::string& u, bool secret) { return u.substr(0, secret ? u.find('/', 9) : u.find('?')); }

static CURLcode perform(CURL* curl, bool secret, const std::string& url, Response& r, curl_slist* hdr, int timeoutS, bool media = false, bool allCa = false)
{
    std::string real = url;
#ifdef HOST_TEST
    if (!media) real = "http://127.0.0.1:9999/" + url.substr(8);  // faux serveur Amazon des tests
#endif
    char err[CURL_ERROR_SIZE] = "";
    curl_easy_setopt(curl, CURLOPT_URL, real.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, hdr);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, err);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &r);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, onHeader);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &r);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 6L);
#ifndef HOST_TEST
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, media ? "http,https" : "https");
#endif
#if !defined(HOST_TEST) || defined(PC_APP)
    curl_easy_setopt(curl, CURLOPT_CAINFO, allCa ? CA_ALL : CA_FILE);
#endif
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, (long)timeoutS);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    CURLcode rc = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &r.status);
    if (rc != CURLE_OK) {
        r.status = 0;
        r.error = err[0] && !secret ? err : curl_easy_strerror(rc);
    }
    LOG("http %ld %s (%u octets) %s", r.status, logUrl(url, secret).c_str(), (unsigned)r.body.size(), r.error.c_str());
    return rc;
}

Response send(const Request& q, void* client)
{
    CURL* curl = client ? (CURL*)client : s_curl;
    Response r;
    curl_easy_reset(curl);
    curl_slist* hdr = nullptr;
    for (auto& h : q.headers) hdr = curl_slist_append(hdr, h.c_str());
    if (!q.cookie.empty()) curl_easy_setopt(curl, CURLOPT_COOKIE, q.cookie.c_str());
    if (q.method != "GET") {
        if (q.method == "POST")
            curl_easy_setopt(curl, CURLOPT_POST, 1L);
        else
            curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, q.method.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)q.body.size());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, q.body.c_str());
        hdr = curl_slist_append(hdr, "Expect:");
    }
    if (perform(curl, q.secret, q.url, r, hdr, q.timeoutS, q.media) == CURLE_PEER_FAILED_VERIFICATION && q.media) {
        r = Response();
        perform(curl, q.secret, q.url, r, hdr, q.timeoutS, true, true);
    }
    curl_slist_free_all(hdr);
    return r;
}

Response sendAudio(const std::string& url, const std::string& bearer, const std::string& model, const std::string& wav)
{
    CURL* curl = s_curl;
    Response r;
    curl_easy_reset(curl);
    curl_mime* m = curl_mime_init(curl);
    auto field = [&](const char* k, const char* v) {
        curl_mimepart* p = curl_mime_addpart(m);
        curl_mime_name(p, k);
        curl_mime_data(p, v, CURL_ZERO_TERMINATED);
    };
    field("model", model.c_str());
    field("language", "fr");
    field("response_format", "json");
    curl_mimepart* f = curl_mime_addpart(m);
    curl_mime_name(f, "file");
    curl_mime_filename(f, "voix.wav");
    curl_mime_type(f, "audio/wav");
    curl_mime_data(f, wav.data(), wav.size());
    curl_easy_setopt(curl, CURLOPT_MIMEPOST, m);
    curl_slist* hdr = curl_slist_append(nullptr, ("Authorization: Bearer " + bearer).c_str());
    hdr = curl_slist_append(hdr, "Expect:");
    perform(curl, false, url, r, hdr, 60);
    curl_slist_free_all(hdr);
    curl_mime_free(m);
    return r;
}
} // namespace net
