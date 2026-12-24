#include "log.h"
#include "platform.h"
#include <cstdarg>
#include <deque>
#include <cstdio>
#include <ctime>
#include <sys/stat.h>

namespace logx {
static FILE* s_file = nullptr;
static std::deque<std::string> s_last;
static platform::Mutex s_mutex;

void init()
{
    mkdir(DATA_DIR_PARENT, 0777);
    mkdir(DATA_DIR, 0777);
    remove(DATA_DIR "/log_prev.txt");
    rename(DATA_DIR "/log.txt", DATA_DIR "/log_prev.txt");
    s_file = fopen(DATA_DIR "/log.txt", "w");
}

void shutdown()
{
    if (s_file) fclose(s_file);
    s_file = nullptr;
}

void write(const char* fmt, ...)
{
    if (!s_file) return;
    char line[600];  // une seule écriture par ligne : deux threads peuvent écrire
    time_t t = time(nullptr);
    struct tm tmv;
    gmtime_r(&t, &tmv);
    int n = (int)strftime(line, sizeof(line), "[%H:%M:%S] ", &tmv);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line + n, sizeof(line) - n, fmt, ap);
    va_end(ap);
    s_mutex.lock();
    s_last.push_back(line);
    if (s_last.size() > 250) s_last.pop_front();
    s_mutex.unlock();
    fprintf(s_file, "%s\n", line);
    fflush(s_file);
}

std::string recent()
{
    std::string o;
    s_mutex.lock();
    for (auto& l : s_last) o += l + "\n";
    s_mutex.unlock();
    return o;
}
} // namespace logx
