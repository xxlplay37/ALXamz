#pragma once
// Ce qui change entre la 3DS et le test sur PC (tests/run.sh, -DHOST_TEST).
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#if defined(PC_APP)
// Le programme PC se place dans son dossier de données au démarrage (pc/start.cpp).
#define DATA_DIR_PARENT "."
#define DATA_DIR "."
#define CA_FILE "res/cacert.pem"
#define CA_ALL "res/cacert_all.pem"
#define CAPS_FILE "res/capabilities.json"
#define RADIO_FILE "res/radios.txt"
#define THUMB "500"            // largeur des photos demandées
#define DEEZER_COVER "cover_big"
#elif defined(HOST_TEST)
#define THUMB "330"
#define DEEZER_COVER "cover_medium"
#define DATA_DIR_PARENT "/tmp"
#ifndef DATA_DIR
#define DATA_DIR "/tmp/alexa3ds"
#endif
#define CA_FILE ""
#define CA_ALL ""
#define CAPS_FILE "../romfs/capabilities.json"
#else
#define THUMB "330"
#define DEEZER_COVER "cover_medium"
#define DATA_DIR_PARENT "sdmc:/3ds"
#define DATA_DIR "sdmc:/3ds/alexa3ds"
#define CA_FILE "romfs:/cacert.pem"
#define CA_ALL "romfs:/cacert_all.pem"  // toutes les racines : radios et images
#define CAPS_FILE "romfs:/capabilities.json"
#define RADIO_FILE "romfs:/radios.txt"
#endif

#ifdef PC_APP
constexpr size_t IMAGE_CACHE = 80 * 1024 * 1024;
#else
constexpr size_t IMAGE_CACHE = 3 * 1024 * 1024;
#endif

namespace platform {
bool randomBytes(void* out, size_t n);
void sleepMs(int ms);
long long nowMs();  // horloge pour mesurer des durées
std::string localIp();
std::string musicDir();                // dossier des MP3
std::vector<std::string> photoDirs();  // dossiers de photos, avec un niveau de sous-dossiers

class Mutex {
public:
    Mutex();
    ~Mutex();
    void lock();
    void unlock();
private:
    void* m_;
};
struct Thread;
// Sound : décodage du son, prioritaire. Background : images, ne doit jamais gêner le reste. Les deux vont sur un autre cœur si la console en a un de libre.
enum Role { Sound, Background };
Thread* startThread(void (*f)(void*), size_t stack, Role role);
void joinThread(Thread* t);
} // namespace platform
