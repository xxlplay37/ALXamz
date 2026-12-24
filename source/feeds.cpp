#include "feeds.h"
#include "lang.h"
#include "log.h"
#include "net.h"
#include "util.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <jansson.h>
#include <map>

namespace feeds {
const Category NEWS[] = {{"À la une", "https://www.franceinfo.fr/titres.rss"}, {"France", "https://www.franceinfo.fr/france.rss"}, {"Monde", "https://www.franceinfo.fr/monde.rss"},
                         {"Sports", "https://www.franceinfo.fr/sports.rss"}, {"Culture", "https://www.franceinfo.fr/culture.rss"}, {"Sciences", "https://www.franceinfo.fr/sciences.rss"}};
const int NEWS_COUNT = sizeof(NEWS) / sizeof(*NEWS);

static net::Response get(const std::string& url, bool secret = false)
{
    net::Request q;
    q.url = url;
    q.media = true;
    q.timeoutS = 20;
    q.secret = secret;
    q.headers = {"User-Agent: ALXamz/1.0 (Nintendo 3DS homebrew)"};
    return net::send(q);
}

// ---------------------------------------------------------------- Actualités
static void utf8(std::string& o, unsigned c)
{
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) (o += (char)(0xC0 | c >> 6)) += (char)(0x80 | (c & 63));
    else if (c < 0x10000) ((o += (char)(0xE0 | c >> 12)) += (char)(0x80 | (c >> 6 & 63))) += (char)(0x80 | (c & 63));
    else (((o += (char)(0xF0 | c >> 18)) += (char)(0x80 | (c >> 12 & 63))) += (char)(0x80 | (c >> 6 & 63))) += (char)(0x80 | (c & 63));
}

static std::string entities(const std::string& s)
{
    static const std::map<std::string, unsigned> N = {{"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", ' '}, {"eacute", 0xE9}, {"egrave", 0xE8}, {"ecirc", 0xEA},
                                                      {"agrave", 0xE0}, {"acirc", 0xE2}, {"ccedil", 0xE7}, {"ocirc", 0xF4}, {"icirc", 0xEE}, {"ucirc", 0xFB}, {"ugrave", 0xF9}, {"rsquo", '\''}, {"lsquo", '\''},
                                                      {"laquo", 0xAB}, {"raquo", 0xBB}, {"hellip", 0x2026}, {"ndash", '-'}, {"mdash", '-'}, {"euro", 0x20AC}, {"oelig", 0x153}};
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        size_t e = s[i] == '&' ? s.find(';', i) : std::string::npos;
        if (e == std::string::npos || e - i > 10) {
            o += s[i];
            continue;
        }
        std::string k = s.substr(i + 1, e - i - 1);
        unsigned c = 0;
        if (k.size() > 1 && k[0] == '#') c = k[1] == 'x' || k[1] == 'X' ? strtoul(k.c_str() + 2, nullptr, 16) : strtoul(k.c_str() + 1, nullptr, 10);
        else if (N.count(k)) c = N.at(k);
        if (!c) {
            o += s[i];
            continue;
        }
        if (c == 0xA0 || c == 0x202F || c == 0x2009) c = ' ';  // espaces insécables
        if (c == 0x2019 || c == 0x2018) c = '\'';
        utf8(o, c);
        i = e;
    }
    return o;
}

std::string plainText(const std::string& in)
{
    std::string s = in, o;
    size_t c = s.find("<![CDATA[");
    if (c != std::string::npos) s = s.substr(c + 9, s.find("]]>", c) - c - 9);
    else s = entities(s);  // le HTML est lui-même échappé dans le XML
    bool tag = false;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '<' && i + 1 < s.size() && (isalpha((unsigned char)s[i + 1]) || s[i + 1] == '/')) tag = true;
        if (!tag) o += s[i] == '\n' || s[i] == '\t' || s[i] == '\r' ? ' ' : s[i];
        if (s[i] == '>' && tag) {
            tag = false;
            o += ' ';
        }
    }
    o = entities(o);
    std::string r;
    for (char ch : o)
        if (ch != ' ' || (!r.empty() && r.back() != ' ')) r += ch;
    return trim(r);
}

static std::string element(const std::string& x, const char* name)
{
    std::string a = std::string("<") + name;
    for (size_t p = x.find(a); p != std::string::npos; p = x.find(a, p + 1)) {
        char n = x[p + a.size()];
        if (n != '>' && n != ' ') continue;
        size_t b = x.find('>', p), e = x.find(std::string("</") + name + ">", p);
        if (b == std::string::npos || e == std::string::npos || e < b) return "";
        return x.substr(b + 1, e - b - 1);
    }
    return "";
}

bool parseRss(const std::string& x, std::vector<NewsItem>& out)
{
    out.clear();
    for (size_t p = x.find("<item"); p != std::string::npos && out.size() < 25; p = x.find("<item", p + 5)) {
        std::string it = x.substr(p, x.find("</item>", p) - p);
        NewsItem n;
        n.title = plainText(element(it, "title"));
        n.body = plainText(element(it, "description"));
        n.link = plainText(element(it, "link"));
        for (const char* t : {"<enclosure", "<media:content", "<media:thumbnail"}) {
            size_t a = it.find(t), u = a == std::string::npos ? a : it.find("url=\"", a);
            if (n.image.empty() && u != std::string::npos && u < it.find('>', a)) n.image = entities(it.substr(u + 5, it.find('"', u + 5) - u - 5));
        }
        if (!n.title.empty()) out.push_back(n);
    }
    return !out.empty();
}

bool news(int c, std::vector<NewsItem>& out, std::string& err)
{
    net::Response r = get(NEWS[c < 0 || c >= NEWS_COUNT ? 0 : c].url);
    bool ok = r.ok() && parseRss(r.body, out);
    LOG("actualites: http %ld, %u titres", r.status, (unsigned)out.size());
    if (!ok) err = "Actualités inaccessibles.";
    return ok;
}

// ---------------------------------------------------------------- Paroles
void parseLrc(const std::string& s, std::vector<LyricLine>& out)
{
    out.clear();
    for (size_t p = 0; p < s.size();) {
        size_t e = std::min(s.find('\n', p), s.size());
        std::string l = s.substr(p, e - p);
        p = e + 1;
        std::vector<long long> at;
        int m, n = 0;
        float sec;
        while (sscanf(l.c_str(), "[%d:%f]%n", &m, &sec, &n) == 2 && n > 0) {
            at.push_back((long long)(m * 60000 + sec * 1000));
            l = l.substr(n);
            n = 0;
        }
        for (long long t : at) out.push_back({t, trim(l)});
    }
    std::stable_sort(out.begin(), out.end(), [](const LyricLine& a, const LyricLine& b) { return a.ms < b.ms; });
}

bool lyrics(const std::string& artist, const std::string& title, long long lengthMs, std::vector<LyricLine>& out)
{
    out.clear();
    if (artist.empty() || title.empty()) return false;
    std::string name = title.substr(0, title.find(" ("));
    net::Response r = get("https://lrclib.net/api/search?artist_name=" + urlEncode(artist) + "&track_name=" + urlEncode(name));
    json_t* j = r.ok() ? json_loadb(r.body.data(), r.body.size(), 0, nullptr) : nullptr;
    json_t *x, *best = nullptr;
    size_t i;
    double score = 1e9;
    json_array_foreach(j, i, x)
    {
        // La durée doit correspondre pour que les paroles suivent ; à défaut, une version synchronisée d'abord.
        double d = lengthMs > 0 ? std::abs(json_number_value(json_object_get(x, "duration")) - lengthMs / 1000.0) : 0;
        bool synced = json_is_string(json_object_get(x, "syncedLyrics")), plain = json_is_string(json_object_get(x, "plainLyrics"));
        if (!synced && !plain) continue;
        double sc = d + (synced ? 0 : 30);
        if (sc < score) {
            score = sc;
            best = x;
        }
    }
    const char *sy = json_string_value(json_object_get(best, "syncedLyrics")), *pl = json_string_value(json_object_get(best, "plainLyrics"));
    if (sy && score < 12) parseLrc(sy, out);
    if (out.empty() && pl) {
        std::string s = pl;
        for (size_t p = 0; p <= s.size();) {
            size_t e = std::min(s.find('\n', p), s.size());
            out.push_back({-1, trim(s.substr(p, e - p))});
            p = e + 1;
        }
    }
    json_decref(j);
    LOG("paroles: http %ld, %u lignes, synchronisees %d", r.status, (unsigned)out.size(), !out.empty() && out[0].ms >= 0);
    return !out.empty();
}

// ---------------------------------------------------------------- Calendrier
static long long days(int y, int m, int d)
{
    int a = y - (m <= 2), era = a / 400, yoe = a - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
static void civil(long long z, int& y, int& m, int& d)
{
    z += 719468;
    long long era = z / 146097;
    int doe = (int)(z - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y = (int)(yoe + era * 400) + (m <= 2);
}

// « 20261224T180000Z » ou « 20261224 » -> secondes, heure locale
static bool when(const std::string& v, int offset, long long& t, bool& allDay)
{
    int y, mo, d, h = 0, mi = 0, s = 0;
    if (sscanf(v.c_str(), "%4d%2d%2d", &y, &mo, &d) != 3) return false;
    allDay = v.size() < 15 || v[8] != 'T';
    if (!allDay) sscanf(v.c_str() + 9, "%2d%2d%2d", &h, &mi, &s);
    t = days(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
    if (!allDay && v.back() == 'Z') t += offset;
    return true;
}
static std::string unescape(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++)
        if (s[i] == '\\' && i + 1 < s.size()) {
            i++;
            o += s[i] == 'n' || s[i] == 'N' ? ' ' : s[i];
        } else
            o += s[i];
    return trim(o);
}

void parseIcs(const std::string& in, long long now, int offset, int window, std::vector<CalEvent>& out)
{
    struct Raw {
        CalEvent e;
        std::string uid, rule;
        long long replaces = 0;            // occurrence déplacée d'un événement répété
        std::vector<long long> except;
        bool cancelled = false;
    } r;
    std::vector<Raw> all;
    bool inside = false;
    int nested = 0;  // rappels (VALARM) à l'intérieur d'un événement
    for (size_t p = 0; p < in.size();) {
        std::string l;
        for (;;) {  // une ligne longue continue sur la suivante, qui commence par un espace
            size_t e = std::min(in.find('\n', p), in.size());
            l += in.substr(p, e - p);
            if (!l.empty() && l.back() == '\r') l.pop_back();
            p = e + 1;
            if (p >= in.size() || (in[p] != ' ' && in[p] != '\t')) break;
            p++;
        }
        if (l == "BEGIN:VEVENT") {
            r = Raw();
            inside = true;
            nested = 0;
            continue;
        }
        if (!inside) continue;
        if (l.compare(0, 6, "BEGIN:") == 0) nested++;
        if (l == "END:VEVENT") {
            inside = false;
            if (r.e.start && !r.cancelled) all.push_back(r);
            else if (r.replaces) all.push_back(r);
            continue;
        }
        if (l.compare(0, 4, "END:") == 0) nested--;
        if (nested > 0) continue;
        size_t c = l.find(':'), semi = l.find(';');
        if (c == std::string::npos) continue;
        std::string k = l.substr(0, std::min(c, semi)), v = l.substr(c + 1);
        long long t;
        bool day;
        if (k == "SUMMARY") r.e.title = unescape(v);
        else if (k == "LOCATION") r.e.place = unescape(v);
        else if (k == "UID") r.uid = v;
        else if (k == "RRULE") r.rule = ";" + v + ";";
        else if (k == "STATUS") r.cancelled = v == "CANCELLED";
        else if (k == "DTSTART" && when(v, offset, t, day)) {
            r.e.start = t;
            r.e.allDay = day;
        } else if (k == "DTEND" && when(v, offset, t, day)) r.e.end = t;
        else if (k == "RECURRENCE-ID" && when(v, offset, t, day)) r.replaces = t;
        else if (k == "EXDATE")
            for (size_t a = 0; a < v.size();) {
                size_t e = std::min(v.find(',', a), v.size());
                if (when(v.substr(a, e - a), offset, t, day)) r.except.push_back(t);
                a = e + 1;
            }
    }
    const long long limit = now + window * 86400LL;
    out.clear();
    auto add = [&](const Raw& x, long long start) {
        CalEvent e = x.e;
        long long len = e.end > e.start ? e.end - e.start : e.allDay ? 86400 : 3600;
        e.start = start;
        e.end = start + len;
        if (e.title.empty()) e.title = "(sans titre)";
        if (e.end > now && e.start < limit) out.push_back(e);
    };
    for (auto& x : all) {
        if (x.cancelled) continue;
        if (x.rule.empty()) {
            add(x, x.e.start);
            continue;
        }
        auto part = [&](const char* k) {
            std::string key = std::string(";") + k + "=";
            size_t a = x.rule.find(key);
            return a == std::string::npos ? std::string() : x.rule.substr(a + key.size(), x.rule.find(';', a + key.size()) - a - key.size());
        };
        const std::string freq = part("FREQ"), by = "," + part("BYDAY") + ",";
        const int step = std::max(1, atoi(part("INTERVAL").c_str())), count = atoi(part("COUNT").c_str());
        long long until = limit;
        bool b;
        if (!part("UNTIL").empty() && when(part("UNTIL"), offset, until, b) && b) until += 86399;
        const long long d0 = x.e.start / 86400, tod = x.e.start % 86400, monday = d0 - (d0 + 3) % 7;
        int y0, m0, dd0, seen = 0;
        civil(d0, y0, m0, dd0);
        static const char* W[] = {"MO", "TU", "WE", "TH", "FR", "SA", "SU"};
        for (long long d = d0; d * 86400 + tod <= std::min(until, limit); d++) {
            const int wd = (int)((d + 3) % 7);
            int y, m, dd;
            civil(d, y, m, dd);
            bool hit = false;
            const bool named = by.size() > 2;
            if (freq == "DAILY") hit = (d - d0) % step == 0 && (!named || by.find(std::string(",") + W[wd] + ",") != std::string::npos);
            else if (freq == "WEEKLY") hit = ((d - monday) / 7) % step == 0 && (named ? by.find(std::string(",") + W[wd] + ",") != std::string::npos : wd == (d0 + 3) % 7);
            else if (freq == "MONTHLY" && ((y - y0) * 12 + m - m0) % step == 0) {
                if (!named) hit = dd == dd0;
                else {  // « 2TU » : deuxième mardi ; « -1FR » : dernier vendredi
                    int ny, nm, nd;
                    civil(d + 7, ny, nm, nd);
                    hit = by.find("," + std::to_string((dd - 1) / 7 + 1) + W[wd] + ",") != std::string::npos || (nm != m && by.find(std::string(",-1") + W[wd] + ",") != std::string::npos);
                }
            } else if (freq == "YEARLY") hit = (y - y0) % step == 0 && m == m0 && dd == dd0;
            if (!hit) continue;
            if (count && ++seen > count) break;
            const long long t = d * 86400 + tod;
            bool skip = false;
            for (long long e : x.except) skip = skip || e == t || (e % 86400 == 0 && e / 86400 == d);
            for (auto& o : all) skip = skip || (o.replaces == t && o.uid == x.uid);
            if (!skip) add(x, t);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const CalEvent& a, const CalEvent& b) { return a.start < b.start; });
    if (out.size() > 60) out.resize(60);
}

bool calendar(const std::string& url, long long now, int offset, std::vector<CalEvent>& out, std::string& err)
{
    std::string u = url;
    if (u.compare(0, 9, "webcal://") == 0) u = "https://" + u.substr(9);
    net::Response r = get(u, true);
    bool ok = r.ok() && r.body.find("BEGIN:VCALENDAR") != std::string::npos;
    if (ok) parseIcs(r.body, now, offset, 30, out);
    else err = "Calendrier inaccessible. Vérifie le lien iCal.";
    LOG("calendrier: http %ld, %u evenements", r.status, (unsigned)out.size());
    return ok;
}

std::string dayName(long long t, long long now)
{
    const long long d = t / 86400, n = now / 86400;
    if (d <= n) return lang::tr("Aujourd'hui");
    if (d == n + 1) return lang::tr("Demain");
    int y, m, dd;
    civil(d, y, m, dd);
    return lang::shortDate((d + 4) % 7, dd, m - 1);
}
std::string hour(long long t)
{
    char b[16];
    snprintf(b, sizeof(b), "%02d:%02d", (int)(t % 86400 / 3600), (int)(t % 3600 / 60));
    return b;
}
} // namespace feeds
