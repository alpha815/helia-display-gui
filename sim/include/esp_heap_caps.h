#pragma once

#include <stddef.h>

#define MALLOC_CAP_INTERNAL 0x1
#define MALLOC_CAP_SPIRAM 0x2

size_t heap_caps_get_total_size(unsigned caps);
size_t heap_caps_get_free_size(unsigned caps);
