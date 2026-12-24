// Démarrage de la version PC : dossier de données, fichiers intégrés, puis le même programme que sur la 3DS.
#define SDL_MAIN_HANDLED
#include "window.h"
#include <SDL.h>
#include <cstdio>
#include <string>
#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

extern const unsigned char FONT_BOLD[] = {
#embed "../assets/fonts/Nunito-Bold.ttf"
};
extern const unsigned char FONT_SEMI[] = {
#embed "../assets/fonts/Nunito-SemiBold.ttf"
};
extern const unsigned char FONT_ICONS[] = {
#embed "../assets/fonts/MaterialIconsRound.otf"
};
static const unsigned char CA[] = {
#embed "../romfs/cacert.pem"
};
static const unsigned char CA_FULL[] = {
#embed "../romfs/cacert_all.pem"
};
static const unsigned char CAPS[] = {
#embed "../romfs/capabilities.json"
};
static const unsigned char RADIOS[] = {
#embed "../romfs/radios.txt"
};

int app_main();

static void put(const char* path, const unsigned char* d, size_t n)
{
    if (FILE* f = fopen(path, "wb")) {
        fwrite(d, 1, n, f);
        fclose(f);
    }
}

int main(int argc, char** argv)
{
    SDL_SetMainReady();
#ifdef _WIN32
    // Une seule fenêtre à la fois : deux programmes sur le même compte se gêneraient.
    CreateMutexA(nullptr, FALSE, "ALXamz-instance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND w = FindWindowA(nullptr, "ALXamz")) {
            AllowSetForegroundWindow(ASFW_ANY);
            PostMessageA(w, WM_APP + 2, 0, 0);  // l'autre se remet devant, même si elle était cachée
        }
        return 0;
    }
    WSADATA ws;
    WSAStartup(MAKEWORD(2, 2), &ws);
#endif
    // %APPDATA%\ALXamz sous Windows, ~/.local/share/ALXamz sous Linux
#ifdef HOST_TEST
    const std::string dir = getenv("ALX_DATA") ? getenv("ALX_DATA") : ".";
#else
    char* p = SDL_GetPrefPath(nullptr, "ALXamz");
    const std::string dir = p ? p : ".";
    SDL_free(p);
#endif
#ifdef _WIN32
    SetCurrentDirectoryA(dir.c_str());
    CreateDirectoryA("res", nullptr);
#else
    if (chdir(dir.c_str()) != 0) return 1;
    ::mkdir("res", 0777);
#endif
    put("res/cacert.pem", CA, sizeof(CA));
    put("res/cacert_all.pem", CA_FULL, sizeof(CA_FULL));
    put("res/capabilities.json", CAPS, sizeof(CAPS));
    put("res/radios.txt", RADIOS, sizeof(RADIOS));
    bool quiet = false;  // lancée avec Windows : reste près de l'horloge
    for (int i = 1; i < argc; i++) quiet = quiet || std::string(argv[i]) == "--fond";
    pcapp::loadOptions();
    if (!window::open(quiet && pcapp::background())) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ALXamz", SDL_GetError(), nullptr);
        return 1;
    }
    const int r = app_main();
    window::close();
#ifdef _WIN32
    WSACleanup();
#endif
    return r;
}
