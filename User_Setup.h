#ifndef _USER_SETUP_H_
#define _USER_SETUP_H_

#define USER_SETUP_LOADED

// Display driver selection
#define ILI9341_DRIVER

// SPI pin configuration
#define TFT_MOSI  11
#define TFT_SCLK  12
#define TFT_MISO  13
#define TFT_CS    10
#define TFT_DC    46
#define TFT_RST   -1
#define TFT_BL    45

// Backlight polarity
#define TFT_BACKLIGHT_ON HIGH

// Display resolution
#define TFT_WIDTH  320
#define TFT_HEIGHT 240

// SPI speed
#define SPI_FREQUENCY 80000000
#define SPI_READ_FREQUENCY 20000000

// Colour order
#define TFT_RGB_ORDER TFT_BGR

// Disable touchscreen
#define TOUCH_CS -1

#endif // _USER_SETUP_H_
