#ifndef _USER_SETUP_H_
#define _USER_SETUP_H_

#define USER_SETUP_EN 1
#define USER_SETUP_LOADED

// ========== DISPLAY DRIVER ==========
#define ILI9341_DRIVER 1

// ========== SPI PIN CONFIGURATION ==========
#define TFT_MOSI  11
#define TFT_SCLK  12
#define TFT_MISO  13
#define TFT_CS    10
#define TFT_DC    46
#define TFT_RST   -1
#define TFT_BL    45

// ========== BACKLIGHT ==========
#define TFT_BACKLIGHT_ON HIGH

// ========== DISPLAY RESOLUTION ==========
#define TFT_WIDTH  320
#define TFT_HEIGHT 240

// ========== SPI SPEED ==========
#define SPI_FREQUENCY 80000000
#define SPI_READ_FREQUENCY 20000000

// ========== COLOR and FONTS ==========
#define TFT_RGB_ORDER TFT_BGR

// ========== DISABLE UNUSED FEATURES ==========
#define TOUCH_CS -1

#endif // _USER_SETUP_H_
