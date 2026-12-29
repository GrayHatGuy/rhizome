// Just enough of the Arduino core to run history.cpp, print_file.cpp and plate_cam.cpp on a PC.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <string>
#include <vector>
using String = std::string;
typedef int* SemaphoreHandle_t;
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return new int(0); }
#define portMAX_DELAY 0
#define pdPASS 1
struct Waits {};                                     // thrown where the real one would wait for another task
inline void xSemaphoreTake(SemaphoreHandle_t m, int) { if (*m) throw Waits(); *m = 1; }
inline void xSemaphoreGive(SemaphoreHandle_t m) { *m = 0; }
extern uint32_t fakeMs;
struct Stop {};
void onDelay();                                      // the test's turn, each time a task waits
inline uint32_t millis() { return fakeMs; }
inline void delay(uint32_t n) { fakeMs += n; onDelay(); }
inline uint32_t esp_random() { static uint32_t x = 1; return x = x * 1103515245u + 12345; }
struct FakeSerial { template <class... A> void printf(const char*, A...) {} void println(const char*) {} };
extern FakeSerial Serial;
struct FakeEsp { uint32_t getFreeHeap() { return 200000; } uint32_t getMinFreeHeap() { return 90000; } };
extern FakeEsp ESP;
extern std::vector<std::function<void()>> fakeTasks;
inline int xTaskCreate(void (*f)(void*), const char*, int, void*, int, void*) { fakeTasks.push_back([f] { f(nullptr); }); return pdPASS; }
inline int xTaskCreatePinnedToCore(void (*)(void*), const char*, int, void*, int, void*, int) { return pdPASS; }
inline void vTaskDelete(void*) {}
inline void configTime(int, int, const char*) {}
#if !defined(__GLIBC__) || __GLIBC__ < 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ < 38)
inline size_t strlcpy(char* d, const char* s, size_t n) { snprintf(d, n, "%s", s); return strlen(s); }
#endif
