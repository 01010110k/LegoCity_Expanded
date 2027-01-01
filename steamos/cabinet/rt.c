#include <stdlib.h>
#include <malloc.h>
#include "wimlib/util.h"
#include "wimlib/cpu_features.h"
void *wimlib_malloc(size_t n){return malloc(n);} void wimlib_free_memory(void*p){free(p);} void *wimlib_calloc(size_t a,size_t b){return calloc(a,b);}
void *wimlib_aligned_malloc(size_t n,size_t a){return _aligned_malloc(n,a);} void wimlib_aligned_free(void*p){_aligned_free(p);}
u32 cpu_features=0; void init_cpu_features(void){}
