#pragma once
#include <cstdlib>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
inline void* heap_caps_malloc(size_t n,int){return malloc(n);}
inline void* heap_caps_realloc(void*p,size_t n,int){return realloc(p,n);}
inline size_t heap_caps_get_largest_free_block(int){return 100000;}
