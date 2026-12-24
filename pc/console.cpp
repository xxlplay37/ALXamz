// Fenêtre SDL et imitation de la console : verrous, threads, boutons, clavier.
#include "3ds.h"
#include "gfx.h"
#include "lang.h"
#include "gfx_pc.h"
#include "log.h"
#include "mic.h"
#include "platform.h"
#include "window.h"
#include <SDL.h>
#include <SDL_syswm.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <utility>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
extern "C" BOOLEAN NTAPI SystemFunction036(PVOID, ULONG);  // RtlGenRandom
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

// ---------------------------------------------------------------- Système
namespace platform {
bool randomBytes(void* o, size_t n)
{
#ifdef _WIN32
    return SystemFunction036(o, (ULONG)n);
#else
    FILE* f = fopen("/dev/urandom", "rb");
    bool ok = f && fread(o, 1, n, f) == n;
    if (f) fclose(f);
    return ok;
#endif
}
void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
long long nowMs() { return (long long)osGetTime(); }
std::string localIp()
{
    int s = (int)socket(AF_INET, SOCK_DGRAM, 0);  // rien n'est envoyé : on demande seulement par quelle carte on sortirait
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = htonl(0x08080808);
    socklen_t n = sizeof(a);
    std::string ip;
    if (connect(s, (sockaddr*)&a, sizeof(a)) == 0 && getsockname(s, (sockaddr*)&a, &n) == 0) {
        const uint32_t v = ntohl(a.sin_addr.s_addr);
        ip = std::to_string(v >> 24) + "." + std::to_string(v >> 16 & 255) + "." + std::to_string(v >> 8 & 255) + "." + std::to_string(v & 255);
    }
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
    return ip;
}
Mutex::Mutex() : m_(new std::mutex) {}
Mutex::~Mutex() { delete (std::mutex*)m_; }
void Mutex::lock() { ((std::mutex*)m_)->lock(); }
void Mutex::unlock() { ((std::mutex*)m_)->unlock(); }
struct Thread { std::thread t; };
Thread* startThread(void (*f)(void*), size_t, Role) { return new Thread{std::thread(f, nullptr)}; }
void joinThread(Thread* t)
{
    if (!t) return;
    t->t.join();
    delete t;
}
static std::string known(int id, const char* unixName)
{
#ifdef _WIN32
    wchar_t w[MAX_PATH];
    char b[MAX_PATH * 3];
    if (SHGetFolderPathW(nullptr, id, nullptr, 0, w) != S_OK || !WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof(b), nullptr, nullptr)) return "";
    (void)unixName;
    return b;
#else
    (void)id;
    const char* h = getenv("HOME");
    return std::string(h ? h : ".") + "/" + unixName;
#endif
}
#ifdef _WIN32
std::string musicDir() { return known(CSIDL_MYMUSIC, ""); }
std::vector<std::string> photoDirs() { return {known(CSIDL_MYPICTURES, "")}; }
#else
std::string musicDir() { return known(0, "Musique"); }
std::vector<std::string> photoDirs() { return {known(0, "Images")}; }
#endif
} // namespace platform

void LightLock_Init(LightLock* l) { l->m = new std::mutex; }
void LightLock_Lock(LightLock* l) { ((std::mutex*)l->m)->lock(); }
void LightLock_Unlock(LightLock* l) { ((std::mutex*)l->m)->unlock(); }
struct Event { std::mutex m; std::condition_variable c; bool on = false; };
void LightEvent_Init(LightEvent* e, int) { e->e = new Event; }
void LightEvent_Signal(LightEvent* e)
{
    Event& v = *(Event*)e->e;
    std::lock_guard<std::mutex> g(v.m);
    v.on = true;
    v.c.notify_one();
}
int LightEvent_WaitTimeout(LightEvent* e, s64 ns)
{
    Event& v = *(Event*)e->e;
    std::unique_lock<std::mutex> g(v.m);
    bool ok = v.c.wait_for(g, std::chrono::nanoseconds(ns), [&] { return v.on; });
    v.on = false;
    return !ok;
}
void LightEvent_Wait(LightEvent* e) { while (LightEvent_WaitTimeout(e, 1000000000)) {} }
Thread threadCreate(void (*f)(void*), void* a, size_t, int, int, bool) { return new std::thread(f, a); }
void threadJoin(Thread t, u64)
{
    ((std::thread*)t)->join();
    delete (std::thread*)t;
}
// Horloge qui ne saute pas, mais qui part de l'heure réelle : les minuteurs enregistrés restent justes après un redémarrage.
u64 osGetTime()
{
    using namespace std::chrono;
    static const auto t0 = steady_clock::now();
    static const u64 w0 = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    return w0 + duration_cast<milliseconds>(steady_clock::now() - t0).count();
}

// ---------------------------------------------------------------- Fenêtre
#ifdef HOST_TEST
static void script();
#endif
namespace window {
static SDL_Window* s_win;
static SDL_Renderer* s_ren;
static SDL_Texture* s_tex;
static SDL_Cursor* s_cursors[3];
static unsigned s_down, s_held;
static bool s_quit, s_modal, s_enter, s_right, s_lively, s_out = true;
static float s_mx = -1, s_my = -1, s_wheel;
static Edit* s_edit;
static Uint32 s_input;  // dernier geste
static std::string s_dropped;
static bool s_told = false;  // premier passage en arrière-plan : on l'explique
constexpr size_t MAX_TEXT = 390;

#ifdef _WIN32
static HWND s_hwnd;
static NOTIFYICONDATAW s_tray;
enum { TRAY_MSG = WM_APP + 1, SHOW_MSG = WM_APP + 2, HOTKEY = 1 };
static std::wstring wide(const std::string& s)
{
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size());
    return w;
}
static void copy(wchar_t* d, size_t n, const std::string& s)
{
    const std::wstring w = wide(s);
    const size_t k = std::min(n - 1, w.size());
    memcpy(d, w.data(), k * sizeof(wchar_t));
    d[k] = 0;
}
static void startShell()  // icône près de l'horloge et raccourci Ctrl + Alt + Espace
{
    SDL_SysWMinfo i;
    SDL_VERSION(&i.version);
    if (!SDL_GetWindowWMInfo(s_win, &i) || i.subsystem != SDL_SYSWM_WINDOWS) return;
    s_hwnd = i.info.win.window;
    SDL_EventState(SDL_SYSWMEVENT, SDL_ENABLE);
    if (!RegisterHotKey(s_hwnd, HOTKEY, MOD_CONTROL | MOD_ALT | 0x4000, VK_SPACE)) LOG("raccourci deja pris par un autre programme");
    s_tray = {};
    s_tray.cbSize = sizeof(s_tray);
    s_tray.hWnd = s_hwnd;
    s_tray.uID = 1;
    s_tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    s_tray.uCallbackMessage = TRAY_MSG;
    s_tray.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    copy(s_tray.szTip, 128, "ALXamz");
    Shell_NotifyIconW(NIM_ADD, &s_tray);
}
static void stopShell()
{
    if (!s_hwnd) return;
    UnregisterHotKey(s_hwnd, HOTKEY);
    Shell_NotifyIconW(NIM_DELETE, &s_tray);
    s_hwnd = nullptr;
}
static void shellMessage(UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_HOTKEY && w == HOTKEY) s_down |= KEY_L;
    else if (m == SHOW_MSG) show();
    else if (m == TRAY_MSG && (l == WM_LBUTTONUP || l == NIN_BALLOONUSERCLICK)) show();
    else if (m == TRAY_MSG && l == WM_RBUTTONUP) {
        HMENU h = CreatePopupMenu();
        AppendMenuW(h, MF_STRING, 1, wide(lang::tr("Ouvrir ALXamz")).c_str());
        AppendMenuW(h, MF_STRING, 2, (wide(lang::tr("Parler à Alexa")) + L"\tCtrl+Alt+Espace").c_str());
        AppendMenuW(h, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(h, MF_STRING, 3, wide(lang::tr("Quitter")).c_str());
        POINT p;
        GetCursorPos(&p);
        SetForegroundWindow(s_hwnd);  // sinon le menu ne se referme pas quand on clique ailleurs
        const int k = TrackPopupMenu(h, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, s_hwnd, nullptr);
        DestroyMenu(h);
        if (k == 1) show();
        if (k == 2) s_down |= KEY_L;
        if (k == 3) s_quit = true;
    }
}
#else
static void startShell() {}
static void stopShell() {}
#endif
void show()
{
    SDL_ShowWindow(s_win);
    if (SDL_GetWindowFlags(s_win) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(s_win);
    SDL_RaiseWindow(s_win);
    s_input = SDL_GetTicks();
}
bool hidden() { return SDL_GetWindowFlags(s_win) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED); }
bool focused() { return SDL_GetWindowFlags(s_win) & SDL_WINDOW_INPUT_FOCUS; }
void notify(const std::string& title, const std::string& text)
{
    LOG("notification");
#ifdef _WIN32
    if (!s_hwnd) return;
    NOTIFYICONDATAW n = s_tray;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_USER | NIIF_NOSOUND;
    copy(n.szInfoTitle, 64, lang::tr(title));
    copy(n.szInfo, 256, lang::tr(text));
    Shell_NotifyIconW(NIM_MODIFY, &n);
    if (!focused()) SDL_FlashWindow(s_win, SDL_FLASH_BRIEFLY);
#else
    (void)title;
    (void)text;
#endif
}
std::string takeDropped() { return std::exchange(s_dropped, std::string()); }

static float s_zoom = 1;
static void layout()
{
    int w = 1, h = 1;
    SDL_GetRendererOutputSize(s_ren, &w, &h);
    float dpi = 96;
    if (SDL_GetDisplayDPI(std::max(0, SDL_GetWindowDisplayIndex(s_win)), nullptr, &dpi, nullptr) != 0 || dpi < 48) dpi = 96;
#ifndef _WIN32
    dpi = getenv("ALX_SCALE") ? 96 * (float)atof(getenv("ALX_SCALE")) : 96;
#endif
    const float k = std::min(4.0f, std::max(1.0f, std::floor(dpi / 96 * 4 + 0.5f) / 4)) * s_zoom;
    gfx::resize(std::max(1, w), std::max(1, h), k);
    if (s_tex) SDL_DestroyTexture(s_tex);
    s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, gfx::surface.w, gfx::surface.h);
}

void copy(const std::string& text) { SDL_SetClipboardText(text.c_str()); }
void setZoom(float z)
{
    if (z == s_zoom) return;
    s_zoom = z;
    if (s_ren) layout();
}
int systemLanguage()
{
    int l = lang::EN;
    if (SDL_Locale* a = SDL_GetPreferredLocales()) {
        if (a->language) {
            static const char* const C[] = {"fr", "en", "es", "de", "it"};
            for (int i = 0; i < lang::COUNT; i++)
                if (!strcmp(a->language, C[i])) l = i;
        }
        SDL_free(a);
    }
#ifdef HOST_TEST
    l = lang::FR;
#endif
    return l;
}

bool open(bool quiet)
{
    SDL_SetHint("SDL_QUIT_ON_LAST_WINDOW_CLOSE", "0");
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0 && SDL_Init(SDL_INIT_VIDEO) != 0) return false;
    float dpi = 96;
#ifdef _WIN32
    if (SDL_GetDisplayDPI(0, nullptr, &dpi, nullptr) != 0 || dpi < 96) dpi = 96;
#endif
    const float k = dpi / 96;
    SDL_Rect room = {0, 0, 1366, 768};
    SDL_GetDisplayUsableBounds(0, &room);
    const int w = std::min((int)(1280 * k), room.w * 95 / 100), h = std::min((int)(800 * k), room.h * 92 / 100);
    s_win = SDL_CreateWindow("ALXamz", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (quiet ? SDL_WINDOW_HIDDEN : 0));
    if (!s_win) return false;
    SDL_SetWindowMinimumSize(s_win, std::min(w, (int)(760 * k)), std::min(h, (int)(540 * k)));
    s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!s_ren) s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_SOFTWARE);
    s_cursors[Arrow] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
    s_cursors[Hand] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_HAND);
    s_cursors[Beam] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_IBEAM);
    SDL_StartTextInput();
    if (s_ren) layout();
    startShell();
    pcapp::apply();
    return s_ren != nullptr;
}
void close()
{
    stopShell();
    if (s_tex) SDL_DestroyTexture(s_tex);
    s_tex = nullptr;
    if (s_ren) SDL_DestroyRenderer(s_ren);
    if (s_win) SDL_DestroyWindow(s_win);
    SDL_Quit();
}
bool fullscreen() { return SDL_GetWindowFlags(s_win) & SDL_WINDOW_FULLSCREEN_DESKTOP; }
void toggleFullscreen()
{
    SDL_SetWindowFullscreen(s_win, fullscreen() ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    s_held = 0;
    layout();
}
void setTopmost(bool on) { SDL_SetWindowAlwaysOnTop(s_win, on ? SDL_TRUE : SDL_FALSE); }
void setTheme(bool dark, uint32_t caption)
{
#ifdef _WIN32
    static uint32_t last = 1;
    if (last == caption) return;
    last = caption;
    typedef HRESULT(WINAPI * Set)(HWND, DWORD, LPCVOID, DWORD);
    static const HMODULE lib = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static const Set set = lib ? (Set)(void*)GetProcAddress(lib, "DwmSetWindowAttribute") : nullptr;
    const HWND h = GetActiveWindow() ? GetActiveWindow() : FindWindowW(nullptr, L"ALXamz");
    if (!set || !h) return;
    const BOOL d = dark;
    const DWORD c = caption & 0xFFFFFF;
    set(h, 20, &d, sizeof(d));  // barre de titre sombre (Windows 10 et 11)
    set(h, 35, &c, sizeof(c));  // même couleur que l'application (Windows 11)
#else
    (void)dark;
    (void)caption;
#endif
}
void edit(Edit* e, bool modal) { s_edit = e; s_modal = modal; }
bool takeEnter() { return std::exchange(s_enter, false); }
bool takeRight() { return std::exchange(s_right, false); }
float takeWheel() { return std::exchange(s_wheel, 0.0f); }
unsigned keysDown() { return s_down; }
unsigned keysHeld() { return s_held; }
void clearKeys() { s_down = s_held = 0; s_enter = s_right = false; s_wheel = 0; }
void mouse(float& x, float& y) { x = s_out ? -1 : s_mx; y = s_out ? -1 : s_my; }
void lively(bool on) { s_lively = on; }
void openUrl(const std::string& url)
{
#ifdef HOST_TEST
    LOG("navigateur : %s", url.c_str());
#else
    if (url.compare(0, 4, "http") == 0) SDL_OpenURL(url.c_str());
#endif
}
void cursor(Cursor c)
{
    static int last = -1;
    if (last != c && s_cursors[c]) SDL_SetCursor(s_cursors[c]);
    last = c;
}

static void place(int x, int y)  // souris -> unités d'interface, y compris sur les écrans à forte densité
{
    int w, h, pw, ph;
    SDL_GetWindowSize(s_win, &w, &h);
    SDL_GetRendererOutputSize(s_ren, &pw, &ph);
    s_mx = x * (w > 0 ? (float)pw / w : 1) / gfx::scale();
    s_my = y * (h > 0 ? (float)ph / h : 1) / gfx::scale();
    s_out = false;
}

static void insert(std::string t)
{
    for (char& c : t) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    Edit& e = *s_edit;
    const size_t a = std::min(e.caret, e.anchor), b = std::max(e.caret, e.anchor);
    if (e.text.size() - (b - a) + t.size() > MAX_TEXT) return;
    e.text.replace(a, b - a, t);
    e.caret = e.anchor = a + t.size();
}
static bool editKey(const SDL_Keysym& k)  // vrai : la touche a servi au texte
{
    Edit& e = *s_edit;
    auto prev = [&](size_t p) { while (p > 0 && (e.text[--p] & 0xC0) == 0x80) {} return p; };
    auto next = [&](size_t p) { if (p < e.text.size()) p++; while (p < e.text.size() && (e.text[p] & 0xC0) == 0x80) p++; return p; };
    const bool ctrl = k.mod & (KMOD_CTRL | KMOD_GUI), shift = k.mod & KMOD_SHIFT, empty = e.text.empty();
    const size_t a = std::min(e.caret, e.anchor), b = std::max(e.caret, e.anchor);
    auto move = [&](size_t to) { e.caret = to; if (!shift) e.anchor = to; return true; };
    if (ctrl && k.sym == SDLK_v) {
        if (char* c = SDL_GetClipboardText()) {
            insert(c);
            SDL_free(c);
        }
        return true;
    }
    if (k.sym == SDLK_RETURN || k.sym == SDLK_KP_ENTER) return s_enter = true;
    if (empty) return s_modal && k.sym != SDLK_ESCAPE;
    switch (k.sym) {
    case SDLK_ESCAPE:
        if (s_modal) return false;
        e.set("");
        return true;
    case SDLK_BACKSPACE: if (a == b) e.anchor = prev(e.caret); insert(""); return true;
    case SDLK_DELETE: if (a == b) e.anchor = next(e.caret); insert(""); return true;
    case SDLK_LEFT: return !ctrl && move(a != b && !shift ? a : prev(e.caret));
    case SDLK_RIGHT: return !ctrl && move(a != b && !shift ? b : next(e.caret));
    case SDLK_HOME: return move(0);
    case SDLK_END: return move(e.text.size());
    case SDLK_SPACE: return true;  // écrit par SDL_TEXTINPUT
    case SDLK_a: if (ctrl) { e.anchor = 0; e.caret = e.text.size(); } return true;
    case SDLK_c: case SDLK_x:
        if (ctrl && a != b) {
            SDL_SetClipboardText(e.text.substr(a, b - a).c_str());
            if (k.sym == SDLK_x) insert("");
        }
        return true;
    }
    return false;
}
static unsigned keyOf(const SDL_Keysym& k)
{
    const bool ctrl = k.mod & KMOD_CTRL;
    switch (k.sym) {
    case SDLK_SPACE: return KEY_L;
    case SDLK_RETURN: case SDLK_KP_ENTER: return KEY_A;
    case SDLK_ESCAPE: return KEY_B;
    case SDLK_p: return ctrl ? KEY_X : 0;
    case SDLK_AUDIOPLAY: return KEY_X;
    case SDLK_F5: return KEY_Y;
    case SDLK_F2: return KEY_SELECT;
    case SDLK_LEFT: return ctrl ? KEY_CPAD_LEFT : KEY_DLEFT;
    case SDLK_RIGHT: return ctrl ? KEY_CPAD_RIGHT : KEY_DRIGHT;
    case SDLK_UP: return KEY_DUP;
    case SDLK_DOWN: return KEY_DDOWN;
    }
    return 0;
}

bool pump()
{
    s_down = 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT: s_quit = true; break;
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_CLOSE) {
                if (pcapp::background()) {
                    if (fullscreen()) toggleFullscreen();
                    SDL_HideWindow(s_win);
                    if (!s_told) notify("ALXamz continue en arrière-plan", "Dis « Alexa », ou appuie sur Ctrl + Alt + Espace. Pour quitter : clic droit sur l'icône près de l'horloge.");
                    s_told = true;
                } else s_quit = true;
            }
            if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) layout();
            if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) s_held = 0;
            if (e.window.event == SDL_WINDOWEVENT_LEAVE && !(s_held & KEY_TOUCH)) s_out = true;
            break;
        case SDL_KEYDOWN: {
            if (e.key.keysym.sym == SDLK_F11 || (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                if (!e.key.repeat) toggleFullscreen();
                break;
            }
            if (s_edit && editKey(e.key.keysym)) break;
            const unsigned k = keyOf(e.key.keysym);
            if (!e.key.repeat || (k & (KEY_CPAD_LEFT | KEY_CPAD_RIGHT))) {
                s_down |= k;
                s_held |= k;
            }
            break;
        }
        case SDL_KEYUP:
            s_held &= ~keyOf(e.key.keysym);
            if (e.key.keysym.sym == SDLK_LEFT || e.key.keysym.sym == SDLK_RIGHT) s_held &= ~(KEY_CPAD_LEFT | KEY_CPAD_RIGHT | KEY_DLEFT | KEY_DRIGHT);
            break;
        case SDL_TEXTINPUT:
            // Espace dans un champ vide : c'est la touche pour parler.
            if (s_edit && (s_modal || !s_edit->text.empty() || strcmp(e.text.text, " ") != 0)) insert(e.text.text);
            break;
        case SDL_MOUSEMOTION: place(e.motion.x, e.motion.y); break;
        case SDL_MOUSEBUTTONDOWN:
            place(e.button.x, e.button.y);
            if (e.button.button == SDL_BUTTON_LEFT) {
                s_down |= KEY_TOUCH;
                s_held |= KEY_TOUCH;
                SDL_CaptureMouse(SDL_TRUE);
            } else if (e.button.button == SDL_BUTTON_RIGHT) s_right = true;
            else if (e.button.button == SDL_BUTTON_X1) s_down |= KEY_B;  // bouton « précédent » de la souris
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button != SDL_BUTTON_LEFT) break;
            place(e.button.x, e.button.y);
            s_held &= ~KEY_TOUCH;
            SDL_CaptureMouse(SDL_FALSE);
            break;
        case SDL_DROPFILE: {
            std::string p = e.drop.file ? e.drop.file : "", x = p.size() > 4 ? p.substr(p.size() - 4) : "";
            SDL_free(e.drop.file);
            for (char& c : x) c |= 32;
            if (x == ".mp3" || x == ".aac") s_dropped += (s_dropped.empty() ? "" : "\n") + p;
            break;
        }
#ifdef _WIN32
        case SDL_SYSWMEVENT:
            shellMessage(e.syswm.msg->msg.win.msg, e.syswm.msg->msg.win.wParam, e.syswm.msg->msg.win.lParam);
            continue;
#endif
        case SDL_MOUSEWHEEL: s_wheel -= e.wheel.preciseY * 72; break;
        default: continue;
        }
        s_input = SDL_GetTicks();
    }
#ifdef HOST_TEST
    script();
#endif
    return !s_quit;
}

void present()
{
    const gfx::Surface& s = gfx::surface;
    if (!hidden()) {
    if (s_tex) SDL_UpdateTexture(s_tex, nullptr, s.px.data(), s.w * 4);
    SDL_RenderClear(s_ren);
    if (s_tex) SDL_RenderCopy(s_ren, s_tex, nullptr, nullptr);
    SDL_RenderPresent(s_ren);
    }
    // 60 images par seconde quand on s'en sert, 20 au repos. L'attente s'arrête au premier geste.
    static Uint32 last = 0;
    const Uint32 flags = SDL_GetWindowFlags(s_win);
    (void)flags;
    const int want = hidden() ? 60 : s_lively || SDL_GetTicks() - s_input < 700 ? 16 : 50, left = want - (int)(SDL_GetTicks() - last);
    if (left > 0) {
        if (want == 16) SDL_Delay(left);
        else SDL_WaitEventTimeout(nullptr, left);
    }
    last = SDL_GetTicks();
}
} // namespace window

namespace gfx {
void windowInit() {}
void windowExit() {}
void windowPresent() { window::present(); }
}

#ifdef HOST_TEST
// Tests automatiques : ALX_SCRIPT donne un fichier de commandes (attendre, toucher, taper, enregistrer l'image).
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
static std::vector<std::string> s_script;
static size_t s_line;
static u64 s_waitUntil;
static int s_release;
static std::string s_typed;
static void script()
{
    using namespace window;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        if (FILE* f = fopen(getenv("ALX_SCRIPT") ? getenv("ALX_SCRIPT") : "", "r")) {
            char l[400];
            while (fgets(l, sizeof(l), f)) s_script.push_back(std::string(l, strcspn(l, "\r\n")));
            fclose(f);
        }
    }
    if (s_release) {
        if (!--s_release) s_held = 0;
        return;
    }
    if (osGetTime() < s_waitUntil || s_line >= s_script.size()) return;
    std::string c = s_script[s_line++];
    int a, b;
    char w[300];
    SDL_Keysym k = {};
    auto at = [&] { s_mx = a; s_my = b; s_out = false; };
    if (sscanf(c.c_str(), "wait %d", &a) == 1) s_waitUntil = osGetTime() + a;
    else if (sscanf(c.c_str(), "tap %d %d", &a, &b) == 2) {
        at();
        s_down |= KEY_TOUCH;
        s_held |= KEY_TOUCH;
        s_release = 3;
    } else if (sscanf(c.c_str(), "down %d %d", &a, &b) == 2) {
        at();
        s_down |= KEY_TOUCH;
        s_held |= KEY_TOUCH;
    } else if (c == "up") s_held = 0;
    else if (sscanf(c.c_str(), "move %d %d", &a, &b) == 2) at();
    else if (sscanf(c.c_str(), "right %d %d", &a, &b) == 2) { at(); s_right = true; }
    else if (sscanf(c.c_str(), "wheel %d", &a) == 1) s_wheel += a;
    else if (sscanf(c.c_str(), "size %d %d", &a, &b) == 2) { SDL_SetWindowSize(s_win, a, b); layout(); }
    else if (sscanf(c.c_str(), "key %d", &a) == 1) {
        s_down |= a;
        s_held |= a;
        s_release = 3;
    } else if (sscanf(c.c_str(), "text %299[^\n]", w) == 1) { if (s_edit) insert(w); }
    else if (c == "enter") { k.sym = SDLK_RETURN; if (s_edit) editKey(k); }
    else if (sscanf(c.c_str(), "type %299[^\n]", w) == 1) s_typed = w;
    else if (sscanf(c.c_str(), "drop %299[^\n]", w) == 1) s_dropped = w;
    else if (c == "f11") {
        SDL_Event x = {};
        x.type = SDL_KEYDOWN;
        x.key.keysym.sym = SDLK_F11;
        SDL_PushEvent(&x);
    }
    else if (c == "notype") s_typed.clear();
    else if (sscanf(c.c_str(), "shot %299s", w) == 1) stbi_write_png(w, gfx::surface.w, gfx::surface.h, 4, gfx::surface.px.data(), gfx::surface.w * 4);
    else if (c == "close") {
        SDL_Event x = {};
        x.type = SDL_WINDOWEVENT;
        x.window.event = SDL_WINDOWEVENT_CLOSE;
        SDL_PushEvent(&x);
    } else if (c == "state") LOG("etat : cachee %d, enregistrement %d", hidden(), mic::recording());
#ifdef _WIN32
    else if (c == "hotkey") PostMessageW(s_hwnd, WM_HOTKEY, HOTKEY, 0);
#endif
    else if (c == "quit") s_down |= KEY_START;
}
#endif

// ---------------------------------------------------------------- Ce que main.cpp appelle
static bool s_alive = true;
bool aptMainLoop() { return s_alive; }
void hidScanInput() { s_alive = window::pump(); }
u32 hidKeysDown() { return window::keysDown(); }
u32 hidKeysHeld() { return window::keysHeld(); }
void hidTouchRead(touchPosition* t)  // l'interface PC lit la souris elle-même
{
    float x, y;
    window::mouse(x, y);
    t->px = (u16)std::max(0.0f, x);
    t->py = (u16)std::max(0.0f, y);
}
void aptSetSleepAllowed(bool) {}
int swkbdInputText(SwkbdState* s, char* out, size_t n)
{
#ifdef HOST_TEST
    std::string t = !s_typed.empty() ? s_typed : window::ask(s->hint, s->initial, s->ok);
#else
    std::string t = window::ask(s->hint, s->initial, s->ok.empty() ? "Valider" : s->ok);
#endif
    if (t.find_first_not_of(' ') == std::string::npos) return SWKBD_BUTTON_LEFT;
    (void)s;
    snprintf(out, n, "%s", t.c_str());
    return SWKBD_BUTTON_RIGHT;
}

// ---------------------------------------------------------------- Réglages du PC
namespace pcapp {
static std::string s_mic;
static bool s_top = false, s_back = false;
static int s_size = 1;
static const struct { const char* name; float k; } SIZES[] = {{"Petite", 0.9f}, {"Normale", 1}, {"Grande", 1.15f}, {"Très grande", 1.3f}};
static void save()
{
    if (FILE* f = fopen("pc.txt", "w")) {
        fprintf(f, "%d\n%s\n%d\n%d\n", s_top, s_mic.c_str(), s_back, s_size);
        fclose(f);
    }
}
void loadOptions()
{
    if (FILE* f = fopen("pc.txt", "r")) {
        std::string v[4];  // premier plan, micro (peut être vide), arrière-plan, taille
        char l[300];
        for (auto& x : v)
            if (fgets(l, sizeof(l), f)) x = std::string(l, strcspn(l, "\r\n"));
        s_top = v[0] == "1";
        s_mic = v[1];
        s_back = v[2] == "1";
        if (v[3].size() == 1 && v[3][0] >= '0' && v[3][0] <= '3') s_size = v[3][0] - '0';
        window::setZoom(SIZES[s_size].k);
        fclose(f);
    }
}
void apply()
{
    if (s_top) window::setTopmost(true);
}
bool background() { return s_back; }
// Démarrage avec Windows : une ligne dans le registre de l'utilisateur, retirée quand on coupe le réglage.
static bool autostart(int set = -1)  // -1 : lit seulement
{
#ifdef _WIN32
    static const wchar_t* KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, KEY, 0, KEY_READ | (set >= 0 ? KEY_WRITE : 0), &k) != ERROR_SUCCESS) return false;
    if (set == 1) {
        wchar_t p[MAX_PATH];
        const DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH);
        const std::wstring v = L"\"" + std::wstring(p, n) + L"\" --fond";
        RegSetValueExW(k, L"ALXamz", 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
    } else if (set == 0) RegDeleteValueW(k, L"ALXamz");
    const bool on = RegQueryValueExW(k, L"ALXamz", nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(k);
    return on;
#else
    static bool on = false;
    if (set >= 0) on = set;
    return on;
#endif
}
static bool s_auto = false, s_asked = false;
std::string micName() { return s_mic; }
std::vector<std::pair<std::string, std::string>> rows()
{
    if (!s_asked) s_auto = autostart();
    s_asked = true;
    auto yes = [](bool b) { return std::string(b ? "Oui" : "Non"); };
    return {{"Microphone", s_mic.empty() ? "Par défaut" : s_mic}, {"Toujours au premier plan", yes(s_top)}, {"Rester en arrière-plan", yes(s_back)}, {"Lancer avec Windows", yes(s_auto)}, {"Taille de l'affichage", SIZES[s_size].name}};
}
void tap(int i)
{
    if (i == 0) {  // micro suivant
        const int n = SDL_GetNumAudioDevices(1);
        int at = -1;
        for (int k = 0; k < n; k++)
            if (const char* d = SDL_GetAudioDeviceName(k, 1)) if (s_mic == d) at = k;
        s_mic = at + 1 < n && SDL_GetAudioDeviceName(at + 1, 1) ? SDL_GetAudioDeviceName(at + 1, 1) : "";
        mic::shutdown();
        mic::init();
    } else if (i == 1) window::setTopmost(s_top = !s_top);
    else if (i == 2) s_back = !s_back;
    else if (i == 3) s_auto = autostart(!s_auto);
    else window::setZoom(SIZES[s_size = (s_size + 1) % 4].k);
    save();
}
}
