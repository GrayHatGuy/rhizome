#pragma once
#include <Arduino.h>

// Caller-owned JPEG buffer in PSRAM. Frames are copied out of the driver, so a slow
// network client never holds the camera.
struct Frame {
  uint8_t* buf = nullptr;
  size_t cap = 0, len = 0;
};

bool frameReserve(Frame& f, size_t n);               // room for n bytes

// Gets one picture from a camera (see core::netSlot for the numbers). Can block for a few
// seconds: call it only from the stream task.
bool camGetJpeg(int cam, Frame& f);
void camRelease(int cam);                            // after a lone snapshot: closes the printer connection
