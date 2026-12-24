#include "remote.h"
#include "lang.h"
#include "log.h"
#include "platform.h"
#include "sync.h"
#include "util.h"
#include <atomic>
#include <cstring>
#include <deque>
#include <jansson.h>
#include <map>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include "compat_net.h"
#include <windows.h>
#include <iphlpapi.h>
#include <shellapi.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
static void blocking(int) {}
#endif

static const char PAGE[] = {
#embed "telecommande.html"
    , 0};
static const char ICON[] = {
#embed "../mobile/res/drawable-nodpi/icone.png"
};
#if __has_embed("../out/ALXamz-Telecommande.apk")
static const char APK[] = {
#embed "../out/ALXamz-Telecommande.apk"
};
constexpr size_t APK_SIZE = sizeof(APK);
#else
static const char APK[1] = {0};
constexpr size_t APK_SIZE = 0;
#endif

namespace remote {
static std::mutex s_lock;  // protège tout ce qui suit
static std::string s_key, s_enc, s_mac, s_boot, s_live = "{}", s_big = "{}", s_error;
static int s_version = 0;
static std::map<std::string, long long> s_sessions;  // dernier numéro reçu de chaque téléphone : un ordre ne peut pas être rejoué
static std::deque<Command> s_queue;
static std::atomic<bool> s_on{false};
static std::atomic<int> s_run{0}, s_clients{0};
static std::atomic<long long> s_seen{-1000000};
static pairing::Server s_pair;  // liaison par code
static std::atomic<long long> s_pairAt{-1000000};
static std::atomic<int> s_wall{0};  // pare-feu : 1 en cours, 2 autorisé, 3 refusé
static std::string s_ip;
static std::vector<std::string> s_ips;
typedef std::lock_guard<std::mutex> Lock;

static void setKey(const std::string& k)
{
    s_key = k;
    s_enc = pairing::hmac(k, "chiffre");
    s_mac = pairing::hmac(k, "signe");
    s_boot = base64Url(randomBytes(9));
    s_sessions.clear();
    s_queue.clear();
}
static void save()
{
    if (FILE* f = fopen("telecommande.txt", "w")) {
        fprintf(f, "%d\n%s\n", s_on.load(), s_key.c_str());
        fclose(f);
    }
}

// ---------------------------------------------------------------- HTTP
static void sendAll(int s, const char* d, size_t n)
{
    while (n) {
        const int k = send(s, d, (int)std::min<size_t>(n, 65536), 0);
        if (k <= 0) return;
        d += k;
        n -= k;
    }
}
static void reply(int s, const char* status, const char* type, const char* d, size_t n, const std::string& extra = "")
{
    const std::string h = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nConnection: close\r\nContent-Length: " + std::to_string(n) + "\r\n" + extra + "\r\n";
    sendAll(s, h.data(), h.size());
    sendAll(s, d, n);
}
static bool readable(int s, int ms)
{
    pollfd p = {};
    p.fd = s;
    p.events = POLLIN;
    return poll(&p, 1, ms) > 0;
}
static bool readRequest(int s, std::string& head, std::string& body)
{
    std::string d;
    size_t end = std::string::npos, need = 0;
    char buf[4096];
    const long long until = platform::nowMs() + 6000;
    while (d.size() < 32768 && platform::nowMs() < until) {
        if (!readable(s, 4000)) return false;
        const int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        d.append(buf, n);
        if (end == std::string::npos) {
            if ((end = d.find("\r\n\r\n")) == std::string::npos) continue;
            head = d.substr(0, end);
            std::string low = head;
            for (char& c : low)
                if (c >= 'A' && c <= 'Z') c += 32;
            const size_t p = low.find("content-length:");
            if (p != std::string::npos) need = strtoul(low.c_str() + p + 15, nullptr, 10);
        }
        if (d.size() >= end + 4 + need) {
            body = d.substr(end + 4, need);
            return true;
        }
    }
    return false;
}
static std::string page()  // {{texte}} : traduit dans la langue de l'application
{
    std::string in = PAGE, out;
    size_t at = 0;
    for (size_t p; (p = in.find("{{", at)) != std::string::npos;) {
        const size_t e = in.find("}}", p);
        if (e == std::string::npos) break;
        out += in.substr(at, p - at);
        const std::string w = in.substr(p + 2, e - p - 2);
        out += w == "APK" ? (APK_SIZE ? "1" : "") : lang::tr(w);
        at = e + 2;
    }
    return out + in.substr(at);
}

// Message : 12 octets au hasard, le texte chiffré, puis 32 octets de signature. La réponse est liée à la question.
static bool same(const std::string& a, const std::string& b)
{
    unsigned char d = a.size() != b.size();
    for (size_t i = 0; i < a.size() && i < b.size(); i++) d |= a[i] ^ b[i];
    return d == 0;
}
static bool api(const std::string& in, std::string& out)
{
    if (in.size() < 46) return false;
    Lock g(s_lock);
    const std::string nonce = in.substr(0, 12), text = in.substr(12, in.size() - 44);
    if (!same(in.substr(in.size() - 32), pairing::hmac(s_mac, "c" + nonce + text))) return false;
    const std::string plain = pairing::chacha20(s_enc, nonce, text);
    json_t* j = json_loadb(plain.data(), plain.size(), 0, nullptr);
    auto str = [](json_t* o, const char* k) { const char* s = json_string_value(json_object_get(o, k)); return std::string(s ? s : ""); };
    std::string answer = "{\"b\":\"" + s_boot + "\"";
    const std::string id = str(j, "s");
    const long long n = json_integer_value(json_object_get(j, "n"));
    if (str(j, "b") == s_boot && !id.empty() && id.size() < 40) {
        if (s_sessions.size() > 300) setKey(std::string(s_key));  // recommence avec un nouveau numéro de lancement
        else if (n > s_sessions[id]) {
            s_sessions[id] = n;
            s_seen = platform::nowMs();
            size_t i;
            json_t* c;
            json_array_foreach(json_object_get(j, "c"), i, c)
            {
                if (s_queue.size() >= 20) break;
                s_queue.push_back({str(c, "k"), str(c, "t"), (int)json_integer_value(json_object_get(c, "a"))});
            }
            answer += ",\"live\":" + s_live + ",\"v\":" + std::to_string(s_version);
            if (json_integer_value(json_object_get(j, "v")) != s_version) answer += ",\"big\":" + s_big;
        }
    }
    json_decref(j);
    answer += "}";
    const std::string mine = randomBytes(12), c = pairing::chacha20(s_enc, mine, answer);
    out = mine + c + pairing::hmac(s_mac, "s" + nonce + mine + c);
    return true;
}
static std::string hex(const std::string& s) { return toHex((const unsigned char*)s.data(), s.size(), false); }
static bool pairOpen() { return platform::nowMs() - s_pairAt < 5000 && !s_pair.code.empty(); }
// Le téléphone prouve qu'il connaît le code affiché ; il reçoit la clé, chiffrée avec ce même code.
static bool pair(const std::string& proof, std::string& out)
{
    Lock g(s_lock);
    if (!pairOpen()) return false;
    if (!same(trim(proof), hex(pairing::hmac(s_pair.key, "demande")))) {
        if (++s_pair.failures >= 5) s_pair.open();  // nouveau code
        LOG("telecommande : mauvais code");
        return false;
    }
    const std::string nonce = randomBytes(12), pad = pairing::hmac(s_pair.key, "cle" + nonce);
    std::string c = s_key;
    for (size_t i = 0; i < c.size(); i++) c[i] ^= pad[i];
    out = hex(nonce + c + pairing::hmac(s_pair.key, "envoi" + nonce + c));
    s_pair.open();  // un code ne sert qu'une fois
    LOG("telecommande : telephone relie par code");
    return true;
}
static void client(int s)
{
    std::string head, body;
    if (readRequest(s, head, body)) {
        const std::string first = head.substr(0, head.find("\r\n"));
        auto is = [&](const char* p) { return first.compare(0, strlen(p), p) == 0; };
        if (is("POST /api ")) {
            std::string out;
            if (api(body, out)) reply(s, "200 OK", "application/octet-stream", out.data(), out.size());
            else reply(s, "403 Refus", "text/plain", "", 0);
        } else if (is("GET /hello ")) {
            std::string id;
            {
                Lock g(s_lock);
                id = "{\"app\":\"ALXamz\",\"id\":\"" + base64Url(pairing::hmac(s_mac, "identite").substr(0, 9)) + "\",\"salt\":\"" + (pairOpen() ? hex(s_pair.salt) : "") + "\"}";
            }
            reply(s, "200 OK", "application/json", id.data(), id.size());
        } else if (is("POST /pair ")) {
            std::string out;
            if (pair(body, out)) reply(s, "200 OK", "text/plain", out.data(), out.size());
            else reply(s, "403 Refus", "text/plain", "", 0);
        } else if (is("GET /icone.png ")) reply(s, "200 OK", "image/png", ICON, sizeof(ICON));
        else if (is("GET /ALXamz-Telecommande.apk ") && APK_SIZE) reply(s, "200 OK", "application/vnd.android.package-archive", APK, APK_SIZE, "Content-Disposition: attachment; filename=\"ALXamz-Telecommande.apk\"\r\n");
        else if (is("GET / ") || is("GET /?")) {
            const std::string h = page();
            reply(s, "200 OK", "text/html; charset=utf-8", h.data(), h.size());
        } else reply(s, "404 Introuvable", "text/plain", "", 0);
    }
    shutdown(s, SHUT_WR);
    char t[256];
    if (readable(s, 500)) recv(s, t, sizeof(t), 0);
    close(s);
    s_clients--;
}
static void serve(int run)
{
    const int ls = (int)socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
#ifndef _WIN32
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#endif
    bool ok = false;
    for (int i = 0; i < 15 && !ok && s_run == run; i++) {  // l'ancienne écoute peut mettre un instant à se fermer
        ok = ::bind(ls, (sockaddr*)&a, sizeof(a)) == 0 && listen(ls, 16) == 0;
        if (!ok) platform::sleepMs(200);
    }
    {
        Lock g(s_lock);
        s_error = ok || s_run != run ? "" : "Port occupé par un autre programme.";
    }
    LOG("telecommande : %s", ok ? "en attente" : "port indisponible");
    while (ok && s_run == run) {
        if (!readable(ls, 200)) continue;
        const int s = (int)accept(ls, nullptr, nullptr);
        if (s < 0) continue;
        blocking(s);
        if (s_clients >= 24) {
            close(s);
            continue;
        }
        s_clients++;
        std::thread(client, s).detach();
    }
    close(ls);
}

// ---------------------------------------------------------------- Côté application
void start()
{
    std::string k;
    bool yes = false;
    if (FILE* f = fopen("telecommande.txt", "r")) {
        char l[80] = "";
        if (fgets(l, sizeof(l), f)) yes = l[0] == '1';
        if (fgets(l, sizeof(l), f)) k = trim(l);
        fclose(f);
    }
    {
        Lock g(s_lock);
        if (k.size() == 22) setKey(k);
    }
    if (yes) enable(true);
}
void stop()
{
    s_run++;
    platform::sleepMs(50);
}
bool on() { return s_on; }
void enable(bool yes)
{
    if (yes == s_on) return;
    const int run = ++s_run;
    {
        Lock g(s_lock);
        if (yes && s_key.empty()) setKey(base64Url(randomBytes(16)));
        s_on = yes && s_key.size() == 22;
        s_queue.clear();
        save();
    }
    s_seen = -1000000;
    if (s_on) std::thread(serve, run).detach();
}
void newKey()
{
    const std::string k = base64Url(randomBytes(16));
    if (k.size() != 22) return;
    Lock g(s_lock);
    setKey(k);
    save();
    s_seen = -1000000;
}
static bool local(const std::string& ip)
{
    return ip.compare(0, 3, "10.") == 0 || ip.compare(0, 8, "192.168.") == 0 || (ip.compare(0, 4, "172.") == 0 && atoi(ip.c_str() + 4) >= 16 && atoi(ip.c_str() + 4) <= 31);
}
static std::vector<std::string> listAddresses()  // la plus probable en premier : une vraie carte réseau reliée à une box
{
    std::vector<std::string> good, other;
#ifdef _WIN32
    ULONG n = 32768;
    std::vector<unsigned char> b(n);
    ULONG e = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, (IP_ADAPTER_ADDRESSES*)b.data(), &n);
    if (e == ERROR_BUFFER_OVERFLOW) {
        b.resize(n);
        e = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, (IP_ADAPTER_ADDRESSES*)b.data(), &n);
    }
    if (e == NO_ERROR)
        for (auto* a = (IP_ADAPTER_ADDRESSES*)b.data(); a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            std::wstring d = a->Description ? a->Description : L"";
            for (auto& c : d) c = towlower(c);
            bool fake = !a->FirstGatewayAddress || (a->IfType != IF_TYPE_ETHERNET_CSMACD && a->IfType != IF_TYPE_IEEE80211);
            for (auto k : {L"virtual", L"vpn", L"tap-", L"hyper-v", L"vmware", L"wireguard", L"tunnel", L"bluetooth"}) fake = fake || d.find(k) != std::wstring::npos;
            for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
                const uint32_t v = ntohl(((sockaddr_in*)u->Address.lpSockaddr)->sin_addr.s_addr);
                const std::string ip = std::to_string(v >> 24) + "." + std::to_string(v >> 16 & 255) + "." + std::to_string(v >> 8 & 255) + "." + std::to_string(v & 255);
                if (!local(ip)) continue;
                if (fake) other.push_back(ip);
                else if (a->IfType == IF_TYPE_IEEE80211) good.insert(good.begin(), ip);
                else good.push_back(ip);
            }
        }
#endif
    good.insert(good.end(), other.begin(), other.end());
    const std::string ip = platform::localIp();
    if (good.empty() && !ip.empty()) good.push_back(ip);
    return good;
}
static void refresh()
{
    static long long at = 0;
    if (at && platform::nowMs() - at < 5000) return;
    at = platform::nowMs();
    s_ips = listAddresses();
    bool still = false;
    for (auto& i : s_ips) still = still || i == s_ip;
    if (!still) s_ip = s_ips.empty() ? "" : s_ips[0];
}
std::string address()
{
    refresh();
    return s_ip.empty() ? "" : s_ip + ":" + std::to_string(PORT);
}
int addresses() { return (int)s_ips.size(); }
void otherAddress()
{
    for (size_t i = 0; i < s_ips.size(); i++)
        if (s_ips[i] == s_ip) {
            s_ip = s_ips[(i + 1) % s_ips.size()];
            return;
        }
}
std::string link()
{
    const std::string a = address();
    Lock g(s_lock);
    return a.empty() || !s_on ? "" : "http://" + a + "/#k=" + s_key;
}
std::string pairCode()
{
    Lock g(s_lock);
    if (!pairOpen()) s_pair.open();
    s_pairAt = platform::nowMs();
    return s_pair.code;
}
void openFirewall()
{
    if (s_wall == 1) return;
#ifdef _WIN32
    s_wall = 1;
    std::thread([] {
        wchar_t exe[MAX_PATH] = L"", sys[MAX_PATH] = L"";
        const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
        GetSystemDirectoryW(sys, MAX_PATH);
        const std::wstring p = exe, net = std::wstring(L"\"") + sys + L"\\netsh.exe\" advfirewall firewall ";
        if (!n || n >= MAX_PATH || p.find(L'%') != std::wstring::npos) {
            s_wall = 3;
            return;
        }
        // Un ancien refus de Windows l'emporte sur toute autorisation : on l'enlève d'abord. Réseau local seulement.
        const std::wstring args = L"/d /s /c \"" + net + L"delete rule name=all program=\"" + p + L"\" & " + net + L"add rule name=\"ALXamz\" dir=in action=allow protocol=TCP localport=" + std::to_wstring(PORT) + L" remoteip=localsubnet profile=any program=\"" + p + L"\"\"";
        const std::wstring cmd = std::wstring(sys) + L"\\cmd.exe";
        SHELLEXECUTEINFOW x = {};
        x.cbSize = sizeof(x);
        x.fMask = SEE_MASK_NOCLOSEPROCESS;
        x.lpVerb = L"runas";
        x.lpFile = cmd.c_str();
        x.lpParameters = args.c_str();
        x.nShow = SW_HIDE;
        DWORD code = 1;
        if (ShellExecuteExW(&x) && x.hProcess) {
            WaitForSingleObject(x.hProcess, 30000);
            GetExitCodeProcess(x.hProcess, &code);
            CloseHandle(x.hProcess);
        }
        LOG("pare-feu : %s", code ? "refuse" : "autorise");
        s_wall = code ? 3 : 2;
    }).detach();
#else
    s_wall = 2;
#endif
}
std::string firewall() { return s_wall == 1 ? "Accepte la demande de Windows..." : s_wall == 2 ? "Pare-feu : autorisé." : s_wall == 3 ? "Pare-feu : refusé." : ""; }
std::string error()
{
    Lock g(s_lock);
    return s_error;
}
bool watching() { return s_on && platform::nowMs() - s_seen < 8000; }
bool next(Command& c)
{
    Lock g(s_lock);
    if (!s_on || s_queue.empty()) return false;
    c = s_queue.front();
    s_queue.pop_front();
    return true;
}
bool due()
{
    static long long at = 0;
    const long long now = platform::nowMs();
    if (!s_on || now - at < 200) return false;
    at = now;
    return true;
}
static json_t* js(const std::string& s)
{
    if (json_t* j = json_stringn(s.data(), s.size())) return j;
    std::string o;  // texte mal codé (étiquette d'un vieux MP3) : on garde l'ASCII
    for (char c : s) o += (unsigned char)c < 0x80 ? c : '?';
    return json_stringn(o.data(), o.size());
}
static std::string dump(json_t* j)
{
    char* d = json_dumps(j, JSON_COMPACT);
    const std::string o = d ? d : "{}";
    free(d);
    json_decref(j);
    return o;
}
void publish(const View& v, const Extra& x)
{
    json_t *l = json_object(), *b = json_object();
    auto flag = [&](const char* k, bool on) { json_object_set_new(l, k, json_boolean(on)); };
    auto num = [](json_t* o, const char* k, long long n) { json_object_set_new(o, k, json_integer(n)); };
    flag("linked", v.linked);
    flag("busy", v.busy);
    flag("rec", v.recording);
    flag("talk", v.speaking);
    flag("ring", v.ringing);
    flag("dialog", v.dialog);
    flag("skip", v.canSkip);
    flag("seek", v.canSeek);
    num(l, "vol", v.prefs.volume);
    num(l, "level", (int)(v.level * 100));
    num(l, "music", v.music);
    num(l, "radio", v.playing);
    num(l, "pos", v.posMs);
    num(l, "len", v.lenMs);
    json_object_set_new(l, "song", js(v.song));
    json_object_set_new(l, "artist", js(lang::tr(v.artist)));
    json_object_set_new(l, "cover", js(x.cover.compare(0, 4, "http") == 0 ? x.cover : ""));
    json_t* t = json_array();
    for (auto& a : v.alerts) {
        json_t* o = json_object();
        json_object_set_new(o, "l", js(lang::tr(a.label)));
        num(o, "left", a.leftMs);
        num(o, "total", a.totalMs);
        json_array_append_new(t, o);
    }
    json_object_set_new(l, "timers", t);

    json_object_set_new(b, "profile", js(v.profile));
    json_object_set_new(b, "light", json_boolean(v.prefs.light));
    num(b, "accent", v.prefs.accent);
    json_object_set_new(b, "homeBusy", json_boolean(x.homeBusy));
    auto list = [&](const char* k, const std::vector<std::string>& s, bool tr = false) {
        json_t* a = json_array();
        for (auto& i : s) json_array_append_new(a, js(tr ? lang::tr(i) : i));
        json_object_set_new(b, k, a);
    };
    list("quick", v.quick);
    list("radios", x.radios);
    list("sounds", x.sounds, true);
    list("notes", v.notes);
    std::vector<Bubble> said;
    ui::recent(said, 30);
    json_t* m = json_array();
    for (auto& i : said) json_array_append_new(m, json_pack("{si so}", "w", (int)i.who, "t", js(i.who == Bubble::Alexa ? i.text : lang::tr(i.text))));
    json_object_set_new(b, "log", m);
    json_t* h = json_array();
    if (x.home)
        for (auto& d : *x.home) {
            if (!d.power && !d.scene && d.info.empty()) continue;
            json_t* o = json_object();
            json_object_set_new(o, "id", js(d.id));
            json_object_set_new(o, "name", js(d.name));
            json_object_set_new(o, "info", js(lang::tr(d.info)));
            json_object_set_new(o, "on", json_boolean(d.on));
            json_object_set_new(o, "power", json_boolean(d.power));
            json_object_set_new(o, "dim", json_boolean(d.dim));
            json_object_set_new(o, "scene", json_boolean(d.scene));
            json_object_set_new(o, "online", json_boolean(d.online));
            num(o, "bright", d.bright);
            json_array_append_new(h, o);
        }
    json_object_set_new(b, "home", h);
    const std::string live = dump(l), big = dump(b);
    Lock g(s_lock);
    s_live = live;
    if (big != s_big) {
        s_big = big;
        s_version++;
    }
}
} // namespace remote
