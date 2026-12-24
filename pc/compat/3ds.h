#pragma once
// Imitation, pour PC, des quelques fonctions de la 3DS utilisées par source/main.cpp. Réalisée dans pc/console.cpp.
#include <cstdint>
#include <cstdlib>
#include <string>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
typedef int32_t Result;
#define R_FAILED(r) ((r) < 0)
#define R_SUCCEEDED(r) ((r) >= 0)
#define U64_MAX UINT64_MAX

struct LightLock { void* m; };
void LightLock_Init(LightLock*); void LightLock_Lock(LightLock*); void LightLock_Unlock(LightLock*);
struct LightEvent { void* e; };
enum { RESET_ONESHOT };
void LightEvent_Init(LightEvent*, int); void LightEvent_Signal(LightEvent*); void LightEvent_Wait(LightEvent*);
int LightEvent_WaitTimeout(LightEvent*, s64 ns);  // 1 si le délai est dépassé

typedef void* Thread;
#define CUR_THREAD_HANDLE 0
Thread threadCreate(void (*f)(void*), void*, size_t, int, int, bool);
void threadJoin(Thread, u64); inline void threadFree(Thread) {}
inline void svcGetThreadPriority(s32* p, int) { *p = 0x30; }
u64 osGetTime();
inline void osSetSpeedupEnable(bool) {}

enum : u32 { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_DRIGHT = 16, KEY_DLEFT = 32, KEY_DUP = 64, KEY_DDOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048, KEY_TOUCH = 1u << 20,
             KEY_CPAD_RIGHT = 1u << 28, KEY_CPAD_LEFT = 1u << 29, KEY_CPAD_UP = 1u << 30, KEY_CPAD_DOWN = 1u << 31 };
struct touchPosition { u16 px, py; };
void hidScanInput(); u32 hidKeysDown(); u32 hidKeysHeld(); void hidTouchRead(touchPosition*);

bool aptMainLoop();
void aptSetSleepAllowed(bool);
enum APT_HookType { APTHOOK_ONSUSPEND, APTHOOK_ONSLEEP, APTHOOK_ONEXIT };
struct aptHookCookie {};
inline void aptHook(aptHookCookie*, void (*)(APT_HookType, void*), void*) {}
inline void aptUnhook(aptHookCookie*) {}

inline void gfxInitDefault() {} inline void gfxExit() {}
inline Result romfsInit() { return 0; } inline void romfsExit() {}
inline Result socInit(u32*, u32) { return 0; } inline void socExit() {}
inline Result sslcInit(int) { return 0; } inline void sslcExit() {}
enum { GSPLCD_SCREEN_BOTH };
inline Result gspLcdInit() { return -1; } inline void gspLcdExit() {}
inline void GSPLCD_PowerOnBacklight(int) {} inline void GSPLCD_PowerOffBacklight(int) {}

struct SwkbdState { std::string hint, initial, ok; };
enum { SWKBD_TYPE_NORMAL, SWKBD_NOTEMPTY_NOTBLANK, SWKBD_BUTTON_LEFT, SWKBD_BUTTON_RIGHT };
inline void swkbdInit(SwkbdState* s, int, int, int) { *s = SwkbdState(); }
inline void swkbdSetHintText(SwkbdState* s, const char* t) { s->hint = t; }
inline void swkbdSetInitialText(SwkbdState* s, const char* t) { s->initial = t; }
inline void swkbdSetValidation(SwkbdState*, int, int, int) {}
inline void swkbdSetButton(SwkbdState* s, int b, const char* t, bool) { if (b == SWKBD_BUTTON_RIGHT) s->ok = t; }
int swkbdInputText(SwkbdState*, char* out, size_t n);
