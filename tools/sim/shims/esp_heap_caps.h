#pragma once
#include <cstdlib>
#define MALLOC_CAP_SPIRAM 0
inline void* heap_caps_malloc(size_t sz, int) { return std::malloc(sz); }
inline void heap_caps_free(void* p) { std::free(p); }
