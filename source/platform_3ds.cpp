#include "platform.h"
#include <3ds.h>
#include <arpa/inet.h>
#include <unistd.h>

namespace platform {
bool randomBytes(void* out, size_t n) { return R_SUCCEEDED(sslcGenerateRandomData((u8*)out, n)); }
void sleepMs(int ms) { svcSleepThread((s64)ms * 1000000); }
long long nowMs() { return osGetTime(); }
std::string musicDir() { return "sdmc:/music"; }
std::vector<std::string> photoDirs() { return {"sdmc:/photos", "sdmc:/DCIM"}; }
std::string localIp()
{
    in_addr a;
    a.s_addr = gethostid();
    return a.s_addr == 0 || a.s_addr == INADDR_NONE || a.s_addr == htonl(INADDR_LOOPBACK) ? "" : inet_ntoa(a);
}

Mutex::Mutex() : m_(new LightLock) { LightLock_Init((LightLock*)m_); }
Mutex::~Mutex() { delete (LightLock*)m_; }
void Mutex::lock() { LightLock_Lock((LightLock*)m_); }
void Mutex::unlock() { LightLock_Unlock((LightLock*)m_); }

Thread* startThread(void (*f)(void*), size_t stack, Role role)
{
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    bool n3ds = false;
    APT_CheckNew3DS(&n3ds);
    ::Thread t = n3ds ? threadCreate(f, nullptr, stack, role == Sound ? prio : prio + 4, 2, false) : nullptr;  // cœur libre de la New 3DS
    if (!t) t = threadCreate(f, nullptr, stack, role == Sound ? prio - 1 : prio + 2, -2, false);
    return (Thread*)t;
}
void joinThread(Thread* t)
{
    if (!t) return;
    threadJoin((::Thread)t, U64_MAX);
    threadFree((::Thread)t);
}
} // namespace platform
