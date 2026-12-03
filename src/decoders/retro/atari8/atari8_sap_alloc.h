#ifndef ATARI8_SAP_ALLOC_H
#define ATARI8_SAP_ALLOC_H
#include <stddef.h>

typedef struct {
    void *user;
    void *(*alloc)(void *user, size_t size);
    void *(*realloc)(void *user, void *ptr, size_t size);
    void (*free)(void *user, void *ptr);
} Atari8SapAllocator;
#endif
