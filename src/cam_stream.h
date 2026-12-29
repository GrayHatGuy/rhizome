#pragma once
#include <ArduinoJson.h>
#include <esp_http_server.h>
#include "camera.h"

void streamBegin();
// Hands the request's socket to the stream task. live = MJPEG video, else one JPEG.
// False if all places are taken; nothing has been sent then.
bool streamAdd(httpd_req_t* r, bool live, int cam);
void streamOnClose(httpd_handle_t server, int fd);
void streamStatus(JsonVariant out);

// Stops the printer's and the network cameras to free memory. Waits for that up to 10 s; false if one was still busy
// then. Ends by itself after 40 s.
bool camHold(bool on);
bool streamOthersWait(int cam);                       // someone waits for a picture of another camera
void streamPoke();                                   // there may be something to do
bool plateCamDue();                                  // plate_cam.cpp wants a picture of the plate
void plateCamLook(const uint8_t* jpg, size_t len);

// Camera page: a snapshot of every camera about every 10 seconds, one camera at a time.
void snapWatch();                          // call while the page is open
void snapStatus(JsonDocument& d);          // adds to each entry of d["cams"]
bool snapCopy(int cam, Frame& out, uint32_t* age = nullptr);   // age in seconds
void snapForget(int cam);
