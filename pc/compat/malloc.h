#pragma once
#include <cstdlib>
#ifdef _WIN32
#include_next <malloc.h>
#endif
inline void* memalign(size_t, size_t n) { return malloc(n); }
