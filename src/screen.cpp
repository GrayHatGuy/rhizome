// A small status screen on the hub, off unless HUB_LCD is set. It only shows things. Drawn in a task of its own with a
// low priority, so a slow or missing screen never holds up the printer connection or the web page.
// What it shows is in screen_core.h; this file talks to the screens.
#include "app.h"
#if HUB_LCD
#include <WiFi.h>
#include "screen_core.h"

static const uint32_t DATA_MS = 2000, STEP_MS = 400, PAGE_MS = 30000, DIM_MS = 600000;

#if HUB_LCD == 1 || HUB_LCD == 2
// ---------- 128x64 OLED on I2C: SSD1306, or SH1106 (its memory is 132 wide, the picture starts at column 2) ----------
#include <Wire.h>
static const int GRID_W = 120, GRID_H = 64, COLUMN = HUB_LCD == 2 ? 2 : 0;
static uint8_t frame[1024];

static bool command(const uint8_t* c, size_t n) {
  Wire.beginTransmission(HUB_LCD_ADDR);
  Wire.write((uint8_t)0x00);
  Wire.write(c, n);
  return Wire.endTransmission() == 0;
}

static bool panelBegin() {
  static bool bus = false;
  if (!bus) { bus = Wire.begin(HUB_LCD_SDA, HUB_LCD_SCL, 400000); Wire.setTimeOut(50); }
  Wire.beginTransmission(HUB_LCD_ADDR);
  if (Wire.endTransmission()) return false;
  static const uint8_t INIT[] = {0xAE,                                     // off while setting up
                                 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, // clock, 64 lines, no offset
#if HUB_LCD == 2
                                 0xAD, 0x8B,                               // its own power supply
#else
                                 0x8D, 0x14,
#endif
                                 0x20, 0x02,                               // page by page, which both can do
                                 HUB_LCD_FLIP ? 0xA0 : 0xA1, HUB_LCD_FLIP ? 0xC0 : 0xC8,
                                 0xDA, 0x12, 0x81, 0x7F, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6};
  if (!command(INIT, sizeof(INIT))) return false;
  static const uint8_t ON[] = {0xAF};
  return command(ON, 1);
}

static bool panelShow(const scr::Grid& g) {
  scr::toPages(g, millis() / 60000 % 9, frame);      // wanders by 8 pixels, against burn-in
  for (int p = 0; p < 8; p++) {
    const uint8_t at[] = {(uint8_t)(0xB0 | p), (uint8_t)(COLUMN & 15), (uint8_t)(0x10 | COLUMN >> 4)};
    if (!command(at, sizeof(at))) return false;
    for (int x = 0; x < 128; x += 64) {
      Wire.beginTransmission(HUB_LCD_ADDR);
      Wire.write((uint8_t)0x40);
      Wire.write(frame + p * 128 + x, 64);
      if (Wire.endTransmission()) return false;
    }
  }
  return true;
}

static void panelDim(bool dim) { const uint8_t c[] = {0x81, (uint8_t)(dim ? 0x08 : 0x7F)}; command(c, sizeof(c)); }

#elif HUB_LCD == 3
// ---------- LilyGO T-Display-S3: ST7789, 320x170, 8-bit parallel. Its pins never change. ----------
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
static const int PANEL_W = 320, PANEL_H = 170, SCALE = 2, GRID_W = PANEL_W / SCALE, GRID_H = PANEL_H / SCALE;
static const int PIN_POWER = 15, PIN_LIGHT = 38, PIN_RD = 9, LIGHT_CHANNEL = 7;   // channel 0 would be a camera's
static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t sent;
static uint16_t* strip;                              // one row of the grid, enlarged

static bool IRAM_ATTR onSent(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void*) {
  BaseType_t woke = pdFALSE;
  xSemaphoreGiveFromISR(sent, &woke);
  return woke == pdTRUE;
}

static void panelLight(int level) {                  // the new core wants the pin here, the old one the channel
#if ESP_IDF_VERSION_MAJOR >= 5
  ledcWrite(PIN_LIGHT, level);
#else
  ledcWrite(LIGHT_CHANNEL, level);
#endif
}

static bool panelBegin() {
  pinMode(PIN_POWER, OUTPUT); digitalWrite(PIN_POWER, HIGH);
  pinMode(PIN_RD, OUTPUT); digitalWrite(PIN_RD, HIGH);
#if ESP_IDF_VERSION_MAJOR >= 5
  ledcAttachChannel(PIN_LIGHT, 5000, 8, LIGHT_CHANNEL);
#else
  ledcSetup(LIGHT_CHANNEL, 5000, 8);
  ledcAttachPin(PIN_LIGHT, LIGHT_CHANNEL);
#endif
  panelLight(0);
  // Made once: after a fault only the panel itself is started again. The driver refuses a second bus.
  if (!sent) sent = xSemaphoreCreateBinary();
  if (!strip) strip = (uint16_t*)heap_caps_malloc(PANEL_W * SCALE * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!sent || !strip) return false;

  static esp_lcd_i80_bus_handle_t bus = nullptr;
  esp_lcd_i80_bus_config_t b;
  memset(&b, 0, sizeof(b));
  b.dc_gpio_num = 7;
  b.wr_gpio_num = 8;
  b.clk_src = LCD_CLK_SRC_PLL160M;
  static const int DATA[] = {39, 40, 41, 42, 45, 46, 47, 48};
  for (int i = 0; i < 8; i++) b.data_gpio_nums[i] = DATA[i];
  b.bus_width = 8;
  b.max_transfer_bytes = PANEL_W * SCALE * 2;
  if (!bus && esp_lcd_new_i80_bus(&b, &bus) != ESP_OK) return false;

  static esp_lcd_panel_io_handle_t io = nullptr;
  esp_lcd_panel_io_i80_config_t c;
  memset(&c, 0, sizeof(c));
  c.cs_gpio_num = 6;
  c.pclk_hz = 8000000;
  c.trans_queue_depth = 4;
  c.on_color_trans_done = onSent;
  c.lcd_cmd_bits = 8;
  c.lcd_param_bits = 8;
  c.dc_levels.dc_data_level = 1;
  c.flags.swap_color_bytes = 1;
  if (!io && esp_lcd_new_panel_io_i80(bus, &c, &io) != ESP_OK) return false;

  esp_lcd_panel_dev_config_t d;
  memset(&d, 0, sizeof(d));
  d.reset_gpio_num = 5;
  d.color_space = ESP_LCD_COLOR_SPACE_RGB;
  d.bits_per_pixel = 16;
  if (!panel && esp_lcd_new_panel_st7789(io, &d, &panel) != ESP_OK) return false;
  xSemaphoreTake(sent, 0);                           // left over from a draw that took too long
  esp_lcd_panel_reset(panel);
  esp_lcd_panel_init(panel);
  esp_lcd_panel_invert_color(panel, true);
  esp_lcd_panel_swap_xy(panel, true);
  esp_lcd_panel_mirror(panel, HUB_LCD_FLIP, !HUB_LCD_FLIP);
  esp_lcd_panel_set_gap(panel, 0, 35);               // the panel uses 170 of the chip's 240 lines
  esp_lcd_panel_disp_on_off(panel, true);
  return true;
}

static bool panelShow(const scr::Grid& g) {
#define RGB(r, gr, bl) (uint16_t)(((r) & 0xF8) << 8 | ((gr) & 0xFC) << 3 | (bl) >> 3)
  static const uint16_t C[scr::COLORS] = {0, RGB(207, 218, 211), RGB(138, 155, 145), RGB(95, 215, 135),
                                          RGB(255, 179, 92), RGB(255, 122, 112), RGB(43, 58, 50)};
#undef RGB
  for (int y = 0; y < g.h; y++) {
    for (int x = 0; x < g.w; x++)
      for (int i = 0; i < SCALE; i++) strip[x * SCALE + i] = C[g.px[y * g.w + x]];
    for (int j = 1; j < SCALE; j++) memcpy(strip + j * PANEL_W, strip, PANEL_W * 2);
    if (esp_lcd_panel_draw_bitmap(panel, 0, y * SCALE, PANEL_W, (y + 1) * SCALE, strip) != ESP_OK) return false;
    if (xSemaphoreTake(sent, pdMS_TO_TICKS(200)) != pdTRUE) return false;
  }
  return true;
}

static void panelDim(bool dim) { panelLight(dim ? 40 : 200); }
#endif

static volatile bool shows = false;
const char* screenState() { return shows ? "on" : "not found"; }

static void task(void*) {
  const size_t N = GRID_W * GRID_H;
  uint8_t* now = (uint8_t*)heap_caps_malloc(N, MALLOC_CAP_SPIRAM);
  uint8_t* last = (uint8_t*)heap_caps_malloc(N, MALLOC_CAP_SPIRAM);
  if (!now || !last) { Serial.println("[screen] no memory"); vTaskDelete(nullptr); }
  scr::Grid g{now, GRID_W, GRID_H};
  JsonDocument d(PsramAllocator::get());
  uint32_t readAt = 0, stepAt = 0, pageAt = 0, busyAt = millis(), drawnAt = 0, step = 0;
  uint8_t page = scr::STATUS;
  bool dim = false, fresh = true;
#if HUB_LCD_BUTTON >= 0
  bool pressed = false;
  pinMode(HUB_LCD_BUTTON, INPUT_PULLUP);
#endif
  for (int tries = 0;; delay(50)) {
    if (!shows) {                                    // one-colour screens may be plugged in later
      if (!panelBegin()) {
        if (!tries++) Serial.println("[screen] no screen found, trying again every minute");
        delay(60000);
        continue;
      }
      Serial.println("[screen] ready");
      shows = fresh = true;
      panelDim(dim = false);
    }
    uint32_t t = millis();
#if HUB_LCD_BUTTON >= 0
    bool down = digitalRead(HUB_LCD_BUTTON) == LOW;
    if (down && !pressed) {
      if (dim) busyAt = t;                           // the first press only wakes it
      else page = (page + 1) % scr::PAGES;
      busyAt = pageAt = t;
      step = 0;
      fresh = true;
    }
    pressed = down;
#endif
    if (page != scr::STATUS && t - pageAt > PAGE_MS) { page = scr::STATUS; step = 0; fresh = true; }
    if (!readAt || t - readAt > DATA_MS) {
      readAt = t ? t : 1;
      d.clear();
      printerStatus(d.to<JsonObject>());
      d.remove("events");
      JsonObject h = d["hub"].to<JsonObject>();
      bool up = WiFi.status() == WL_CONNECTED;
      h["ip"] = up ? WiFi.localIP().toString() : String();
      if (up) h["dbm"] = WiFi.RSSI();
      h["version"] = BR_VERSION;
      h["board"] = HUB_BOARD_NAME;
      h["uptime_min"] = (int)(esp_timer_get_time() / 60000000);
      h["heap_kb"] = (int)(ESP.getFreeHeap() / 1024);
      if (camOnlyGet()) d["link"]["state"] = "camera";
      if (!up) d["link"]["state"] = "no_wifi";
      if (wifiSetupActive() && !up) {
        JsonObject s = h["setup"].to<JsonObject>();
        s["ssid"] = WiFi.softAPSSID();
        s["password"] = String(settingsGet().apPass);
        s["ip"] = WiFi.softAPIP().toString();
      }
      const char* st = d["printer"]["state"] | "";
      bool act = !strcmp(d["link"]["state"] | "", "online") &&
                 (!strcmp(st, "RUNNING") || !strcmp(st, "PAUSE") || !strcmp(st, "PREPARE") || d["printer"]["faults"].size());
      if (act || !h["setup"].isNull()) busyAt = t;   // everything else dims after a while
      fresh = true;
    }
    if (t - stepAt >= STEP_MS) { stepAt = t; step++; fresh = true; }
    bool wantDim = t - busyAt > DIM_MS;
    if (wantDim != dim) panelDim(dim = wantDim);
    if (!fresh) continue;
    fresh = false;
    scr::draw(g, d.as<JsonVariantConst>(), page, step);
    if (drawnAt && t - drawnAt < 60000 && !memcmp(now, last, N)) continue;   // sent again once a minute anyway
    if (!panelShow(g)) { shows = false; tries = 0; Serial.println("[screen] stopped answering"); drawnAt = 0; continue; }
    memcpy(last, now, N);
    drawnAt = t ? t : 1;
  }
}

void screenBegin() { xTaskCreatePinnedToCore(task, "screen", 6144, nullptr, 1, nullptr, 1); }
#else
void screenBegin() {}
const char* screenState() { return nullptr; }
#endif
