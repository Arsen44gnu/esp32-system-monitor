#ifndef CONFIG_H
#define CONFIG_H

// WiFi Configuration
#define WIFI_SSID "Arsen_Asman"
#define WIFI_PASSWORD "A8.amanzhol"
#define WIFI_CONNECT_TIMEOUT_MS 10000

// Server Configuration
#define SERVER_PORT 8888
#define SERVER_BUFFER_SIZE 512
#define SERVER_SOCKET_TIMEOUT_S 1

// LVGL Configuration
#define LV_TICK_PERIOD_MS 5
#define LVGL_TASK_PRIORITY 2
#define LVGL_TASK_STACK_SIZE 4096

// UDP Server Task
#define UDP_TASK_PRIORITY 3
#define UDP_TASK_STACK_SIZE 4096

// Display Configuration
#define DISPLAY_WIDTH 320
#define DISPLAY_HEIGHT 240

// Touch Screen (I2C Capacitive - CST816S/FT6336)
#define TOUCH_SDA_PIN  16   // IO16 - SDA (data)
#define TOUCH_SCL_PIN  15   // IO15 - SCL (clock)
#define TOUCH_RST_PIN  18   // IO18 - RST (reset)
#define TOUCH_INT_PIN  17   // IO17 - INT (interrupt)
#define TOUCH_I2C_ADDR 0x38 // FT6336G address

// Log level (0=off, 1=error, 2=warn, 3=info, 4=debug)
#define LOG_LEVEL 3

#endif // CONFIG_H
