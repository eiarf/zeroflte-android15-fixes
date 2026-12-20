#pragma once
#define RTLD_NEXT ((void*)-1)
#define RTLD_NOW 2
#define RTLD_NOLOAD 4
void *dlsym(void*,const char*); void *dlopen(const char*,int); char *dlerror(void);
