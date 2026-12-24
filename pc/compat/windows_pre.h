#pragma once
// Inclus avant tout le reste sous Windows (option -include).
#ifdef __cplusplus
#include <direct.h>
#include <io.h>
#include <ctime>
#include <sys/stat.h>
inline int mkdir(const char* p, int) { return _mkdir(p); }
#endif
