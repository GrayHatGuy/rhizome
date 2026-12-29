// What this build is for. The build environments in platformio.ini set it; the usage text there explains the flags.
#pragma once

#ifdef ARDUINO_XIAO_ESP32S3
#define HUB_XIAO 1
#ifndef HUB_BOARD
#define HUB_BOARD xiao_s3
#endif
#ifndef HUB_CAMERA
#define HUB_CAMERA 1                                 // looked for at start: a plain XIAO has none
#endif
#ifndef HUB_SD
#define HUB_SD 1
#endif
#else
#define HUB_XIAO 0
#ifndef HUB_BOARD
#error "Set HUB_BOARD, for example -D HUB_BOARD=my_board. See platformio.ini"
#endif
#if HUB_CAMERA
#error "HUB_CAMERA is for the XIAO ESP32S3 Sense only"
#endif
#undef HUB_CAMERA
#define HUB_CAMERA 0
#ifndef HUB_SD
#define HUB_SD 0
#endif
// No guessing on other boards: a wrong pin could drive something else.
#if HUB_SD && !(defined(HUB_SD_CS) && defined(HUB_SD_SCK) && defined(HUB_SD_MISO) && defined(HUB_SD_MOSI))
#error "HUB_SD=1 needs all four card pins: HUB_SD_CS, HUB_SD_SCK, HUB_SD_MISO, HUB_SD_MOSI"
#endif
#endif

// A status screen. 1 = SSD1306, 2 = SH1106, both 128x64 on I2C; 3 = LilyGO T-Display-S3; 0 = none.
// A XIAO looks for an SSD1306 on D4 and D5 and runs without one. Other boards have none unless it is set.
#ifndef HUB_LCD
#if HUB_XIAO
#define HUB_LCD 1
#else
#define HUB_LCD 0
#endif
#endif
#ifndef HUB_LCD_FLIP
#define HUB_LCD_FLIP 0
#endif
#ifndef HUB_LCD_BUTTON
#define HUB_LCD_BUTTON (HUB_LCD == 3 ? 14 : -1)
#endif
#if HUB_LCD == 1 || HUB_LCD == 2
#ifndef HUB_LCD_ADDR
#define HUB_LCD_ADDR 0x3C
#endif
#if HUB_XIAO && !defined(HUB_LCD_SDA)
#define HUB_LCD_SDA 5                                // D4
#endif
#if HUB_XIAO && !defined(HUB_LCD_SCL)
#define HUB_LCD_SCL 6                                // D5
#endif
#if !defined(HUB_LCD_SDA) || !defined(HUB_LCD_SCL)
#error "HUB_LCD=1 or 2 needs the screen's two pins: HUB_LCD_SDA and HUB_LCD_SCL"
#endif
#elif HUB_LCD != 0 && HUB_LCD != 3
#error "HUB_LCD must be 1 (SSD1306), 2 (SH1106) or 3 (T-Display-S3). See platformio.ini"
#endif

#define HUB_STR2(x) #x
#define HUB_STR(x) HUB_STR2(x)
#define HUB_BOARD_NAME HUB_STR(HUB_BOARD)
