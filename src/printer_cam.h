#pragma once
#include "camera.h"

// The printer's own camera (A1/P1 style: JPEG pictures over TLS on port 6000).
// Call only from the stream task: waits for the next picture, about 2 s on an A1 mini.
// On failure returns false and sets problem.
bool printerCamGrab(Frame& f, const char*& problem, bool& damaged);
void printerCamStop();
bool printerCamOpen();
bool printerCamNote(char* out, size_t n);              // for Recent events: how the first pictures after a start went
