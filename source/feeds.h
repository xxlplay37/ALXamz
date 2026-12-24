#pragma once
// Actualités (RSS), paroles (LRCLIB) et calendrier (lien iCal). Testé sur PC.
#include <string>
#include <vector>

struct NewsItem { std::string title, body, image, link; };
struct LyricLine { long long ms; std::string text; };  // ms : -1 si les paroles ne sont pas synchronisées
struct CalEvent {
    std::string title, place;
    long long start = 0, end = 0;  // heure locale, en secondes depuis 1970
    bool allDay = false;
};

namespace feeds {
extern const struct Category { const char *name, *url; } NEWS[];
extern const int NEWS_COUNT;
bool news(int category, std::vector<NewsItem>& out, std::string& err);
bool parseRss(const std::string& xml, std::vector<NewsItem>& out);
std::string plainText(const std::string& html);

bool lyrics(const std::string& artist, const std::string& title, long long lengthMs, std::vector<LyricLine>& out);
void parseLrc(const std::string& s, std::vector<LyricLine>& out);

// now : heure locale en secondes ; offset : décalage du fuseau en secondes (local - UTC).
bool calendar(const std::string& url, long long now, int offset, std::vector<CalEvent>& out, std::string& err);
void parseIcs(const std::string& ics, long long now, int offset, int days, std::vector<CalEvent>& out);
std::string dayName(long long t, long long now);  // « Aujourd'hui », « Demain », « sam. 26 déc. »
std::string hour(long long t);
}
