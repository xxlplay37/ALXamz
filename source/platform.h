#pragma once
// Ce qui change entre la 3DS et le test sur PC (tests/run.sh, -DHOST_TEST).
#include <cstddef>
#include <cstdint>
#include <string>

#ifdef HOST_TEST
#define DATA_DIR_PARENT "/tmp"
#ifndef DATA_DIR
#define DATA_DIR "/tmp/alexa3ds"
#endif
#define CA_FILE ""
#define CA_ALL ""
#define CAPS_FILE "../romfs/capabilities.json"
#else
#define DATA_DIR_PARENT "sdmc:/3ds"
#define DATA_DIR "sdmc:/3ds/alexa3ds"
#define CA_FILE "romfs:/cacert.pem"
#define CA_ALL "romfs:/cacert_all.pem"  // toutes les racines : radios et images
#define CAPS_FILE "romfs:/capabilities.json"
#endif

namespace platform {
bool randomBytes(void* out, size_t n);
void sleepMs(int ms);
long long nowMs();  // horloge pour mesurer des durées
std::string localIp();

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
// `heavy` : décodage du son, placé sur un autre cœur si la console en a un de libre.
Thread* startThread(void (*f)(void*), size_t stack, bool heavy);
void joinThread(Thread* t);
} // namespace platform
