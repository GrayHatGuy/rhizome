// Every encrypted connection takes two buffers of about 16 KB. The core puts them into the chip's small internal memory, where
// Wi-Fi and the camera need the room too, and connecting to the printer opens more than one at a time. The large PSRAM is almost
// empty, so the big pieces go there. The small ones, such as keys, stay inside.
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#include "app.h"

static const size_t BIG = 4096;

static void* take(size_t n, size_t size) {
  if (size && n > SIZE_MAX / size) return nullptr;
  if (n * size >= BIG)
    if (void* p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) return p;
  return heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

#ifndef HUB_TLS_PSRAM
#define HUB_TLS_PSRAM 1
#endif
void tlsMemoryBegin() {
#if HUB_TLS_PSRAM
  mbedtls_platform_set_calloc_free(take, heap_caps_free);
#else
  (void)take;
#endif
}
