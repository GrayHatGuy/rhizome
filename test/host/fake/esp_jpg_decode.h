#pragma once
#include <stddef.h>
#include <stdint.h>
enum { JPG_SCALE_8X, ESP_OK };
template <class R, class W> int esp_jpg_decode(size_t, int, R, W, void*) { return 0; }
