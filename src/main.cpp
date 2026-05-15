#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <lwip/sockets.h>
#include <TFT_eSPI.h>
#include <lvgl.h>
#include <ArduinoJson.h>
#include "config.h"
#include "ui/ui.h"

// ==================== GLOBAL VARIABLES ====================
TFT_eSPI tft = TFT_eSPI();

// Double display buffer for smoother rendering
static lv_color_t buf_1[DISPLAY_WIDTH * 20];
static lv_color_t buf_2[DISPLAY_WIDTH * 20];

// UDP Server variables
static int udp_socket = -1;
static struct sockaddr_in server_addr;
static uint8_t rx_buffer[SERVER_BUFFER_SIZE];

// Synchronization primitives
static SemaphoreHandle_t lvgl_mutex = NULL;
static volatile bool wifi_connected = false;

// ==================== LOGGING HELPER ====================
void log_msg(int level, const char* format, ...) {
    if (level > LOG_LEVEL) return;

    const char* level_str[] = {"FATAL", "ERROR", "WARN", "INFO", "DEBUG"};
    va_list args;
    va_start(args, format);

    Serial.print("[");
    Serial.print(level_str[level]);
    Serial.print("] ");
    vprintf(format, args);
    Serial.println();

    va_end(args);
}

// ==================== LVGL DISPLAY FLUSHING ====================
static void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p)
{
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);

    static uint16_t line_buf[320];

    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);

    for (uint32_t row = 0; row < h; row++) {
        const lv_color_t *row_ptr = color_p + row * w;
        for (uint32_t col = 0; col < w; col++) {
            uint32_t c = row_ptr[col].full;
            uint8_t r = (c >> 16) & 0xFF;
            uint8_t g = (c >>  8) & 0xFF;
            uint8_t b =  c        & 0xFF;
            line_buf[col] = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
        }
        tft.pushColors(line_buf, w, true);
    }

    tft.endWrite();
    lv_disp_flush_ready(disp);
}

// ==================== TOUCH SCREEN (I2C) ====================
static int16_t touch_x = 0;
static int16_t touch_y = 0;
static bool    touch_pressed = false;

void touch_init(void)
{
    Wire.begin(TOUCH_SDA_PIN, TOUCH_SCL_PIN);

    // Reset the touch controller
    if (TOUCH_RST_PIN >= 0) {
        pinMode(TOUCH_RST_PIN, OUTPUT);
        digitalWrite(TOUCH_RST_PIN, LOW);
        delay(10);
        digitalWrite(TOUCH_RST_PIN, HIGH);
        delay(50);
    }
    if (TOUCH_INT_PIN >= 0) {
        pinMode(TOUCH_INT_PIN, INPUT);
    }
    log_msg(3, "Touch I2C initialized (SDA=%d SCL=%d)", TOUCH_SDA_PIN, TOUCH_SCL_PIN);
}

// Read touch coords from FT6336G (correct protocol: 6 bytes from reg 0x02)
// Based on xiaozhi-esp32 reference implementation
void touch_read_i2c(void)
{
    // INT pin is active LOW - skip polling if no touch event
    if (TOUCH_INT_PIN >= 0 && digitalRead(TOUCH_INT_PIN) == HIGH) {
        touch_pressed = false;
        return;
    }

    // Read 6 bytes starting at register 0x02:
    // [0] = touch count, [1]=XH, [2]=XL, [3]=YH, [4]=YL, [5]=unused
    uint8_t buf[6] = {0};

    Wire.beginTransmission(TOUCH_I2C_ADDR);
    Wire.write(0x02);
    Wire.endTransmission(false);

    Wire.requestFrom((uint8_t)TOUCH_I2C_ADDR, (uint8_t)6);
    if (Wire.available() < 6) {
        touch_pressed = false;
        return;
    }
    for (int i = 0; i < 6; i++) buf[i] = Wire.read();

    uint8_t num = buf[0] & 0x0F;
    if (num == 0) {
        touch_pressed = false;
        return;
    }
    touch_x = ((buf[1] & 0x0F) << 8) | buf[2];
    touch_y = ((buf[3] & 0x0F) << 8) | buf[4];
    touch_pressed = true;
}

// LVGL input device callback
static void my_touch_read(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    touch_read_i2c();
    if (touch_pressed) {
        data->point.x = touch_x;
        data->point.y = touch_y;
        data->state = LV_INDEV_STATE_PR;
    } else {
        data->state = LV_INDEV_STATE_REL;
    }
}

// ==================== LVGL TICK TIMER ====================
static void lvgl_tick_cb(void)
{
    lv_tick_inc(LV_TICK_PERIOD_MS);
}

// ==================== WiFi INITIALIZATION ====================
bool init_wifi(void)
{
    log_msg(3, "Connecting to WiFi: %s", WIFI_SSID);

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    uint32_t start_time = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start_time > WIFI_CONNECT_TIMEOUT_MS) {
            log_msg(1, "WiFi connection timeout!");
            return false;
        }
        delay(500);
        Serial.print(".");
    }

    Serial.println();
    log_msg(3, "WiFi connected!");
    log_msg(3, "IP address: %s", WiFi.localIP().toString().c_str());
    log_msg(3, "RSSI: %d dBm", WiFi.RSSI());

    return true;
}

// ==================== TFT INITIALIZATION ====================
void init_display(void)
{
    log_msg(3, "Initializing TFT display...");

    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);  // Black startup screen
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.setCursor(10, 10);
    tft.print("Loading...");

    log_msg(3, "Display initialized: %dx%d", tft.width(), tft.height());
}

// ==================== LVGL INITIALIZATION ====================
void init_lvgl(void)
{
    log_msg(3, "Initializing LVGL...");

    lv_init();

    // Double-buffered draw buffer for smoother UI
    static lv_disp_draw_buf_t draw_buf;
    lv_disp_draw_buf_init(&draw_buf, buf_1, buf_2, DISPLAY_WIDTH * 20);

    // Register display driver
    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = DISPLAY_WIDTH;
    disp_drv.ver_res  = DISPLAY_HEIGHT;
    disp_drv.flush_cb = my_disp_flush;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&disp_drv);

    // Register touch input device
    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type    = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = my_touch_read;
    lv_indev_drv_register(&indev_drv);

    log_msg(3, "LVGL initialized with touch input");
}

// ==================== UDP SERVER TASK ====================
void udp_server_task(void *pvParameters)
{
    log_msg(3, "[UDP] Starting UDP server on port %d", SERVER_PORT);

    udp_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udp_socket < 0) {
        log_msg(1, "[UDP] Failed to create socket");
        vTaskDelete(NULL);
        return;
    }

    int timeout_s = SERVER_SOCKET_TIMEOUT_S;
    setsockopt(udp_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout_s, sizeof(timeout_s));

    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port        = htons(SERVER_PORT);

    if (bind(udp_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        log_msg(1, "[UDP] Failed to bind socket");
        close(udp_socket);
        vTaskDelete(NULL);
        return;
    }

    log_msg(3, "[UDP] Server listening...");

    struct sockaddr_in client_addr;
    socklen_t client_addr_len = sizeof(client_addr);

    while (1) {
        int recv_len = recvfrom(udp_socket, rx_buffer, SERVER_BUFFER_SIZE - 1, 0,
                                (struct sockaddr*)&client_addr, &client_addr_len);

        if (recv_len > 0) {
            rx_buffer[recv_len] = '\0';
            log_msg(4, "[UDP] Received %d bytes", recv_len);

            StaticJsonDocument<512> doc;
            DeserializationError error = deserializeJson(doc, rx_buffer);

            if (!error) {
                int cpu       = doc["cpu"]       | 0;
                int cpu_temp  = doc["cpu_temp"]  | 0;
                int cpu_clock = doc["cpu_clock"] | 0;
                int gpu       = doc["gpu"]       | 0;
                int gpu_temp  = doc["gpu_temp"]  | 0;
                int gpu_clock = doc["gpu_clock"] | 0;
                int ram       = doc["ram"]       | 0;
                int hdd       = doc["hdd"]       | 0;
                int hdd_temp  = doc["hdd_temp"]  | 0;
                const char* date_str = doc["date"] | "YYYY.MM.DD";
                const char* time_str = doc["time"] | "00:00";

                if (xSemaphoreTake(lvgl_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {

                    // ── CPU block ──────────────────────────────────────────
                    lv_label_set_text_fmt(ui_CPU_, "%d%%", cpu);
                    lv_arc_set_value(ui_Arc1, cpu);          // Arc fills with CPU%
                    lv_label_set_text_fmt(ui_TEMP,  "%d C",   cpu_temp);
                    lv_label_set_text_fmt(ui_CLOCK, "%d MHz", cpu_clock);
                    // Color arc red when temp > 80
                    if (cpu_temp > 80) {
                        lv_obj_set_style_arc_color(ui_Arc1, lv_color_hex(0xFF2200), LV_PART_INDICATOR | LV_STATE_DEFAULT);
                    } else if (cpu_temp > 60) {
                        lv_obj_set_style_arc_color(ui_Arc1, lv_color_hex(0xFF8800), LV_PART_INDICATOR | LV_STATE_DEFAULT);
                    } else {
                        lv_obj_set_style_arc_color(ui_Arc1, lv_color_hex(0xF90000), LV_PART_INDICATOR | LV_STATE_DEFAULT);
                    }

                    // ── GPU block ──────────────────────────────────────────
                    lv_label_set_text_fmt(ui_Label4, "%d%%", gpu);
                    lv_arc_set_value(ui_Arc2, gpu);
                    lv_label_set_text_fmt(ui_TEMP1,  "%d C",   gpu_temp);
                    lv_label_set_text_fmt(ui_CLOCK1, "%d MHz", gpu_clock);
                    // Also update bars (Bar1/Bar3 under the panels)
                    lv_bar_set_value(ui_Bar1, cpu, LV_ANIM_ON);
                    lv_bar_set_value(ui_Bar2, ram, LV_ANIM_ON);
                    lv_bar_set_value(ui_Bar3, gpu, LV_ANIM_ON);
                    lv_bar_set_value(ui_Bar4, gpu_temp, LV_ANIM_ON);

                    // ── RAM block ──────────────────────────────────────────
                    lv_arc_set_value(ui_Arc3, ram);
                    lv_label_set_text_fmt(ui_HDD1, "%d%%", ram);

                    // ── HDD block ──────────────────────────────────────────
                    lv_bar_set_value(ui_Bar5, hdd, LV_ANIM_ON);
                    lv_label_set_text_fmt(ui_HDD2, "%d%% %dC", hdd, hdd_temp);
                    lv_label_set_text_fmt(ui_TEMP3, "%d C", hdd_temp);

                    // ── Date & Time ────────────────────────────────────────
                    lv_label_set_text(ui_DATE1, date_str);
                    lv_label_set_text(ui_DATE3, time_str);

                    xSemaphoreGive(lvgl_mutex);
                }
            } else {
                log_msg(1, "[UDP] JSON parse failed: %s", error.c_str());
            }

        } else if (recv_len < 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

// ==================== LVGL TIMER TASK ====================
void lvgl_handler_task(void *pvParameters)
{
    log_msg(3, "[LVGL] Starting LVGL timer handler task");

    while (1) {
        if (xSemaphoreTake(lvgl_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
            lv_task_handler();
            xSemaphoreGive(lvgl_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(LV_TICK_PERIOD_MS));
    }
}

// ==================== SETUP ====================
void setup()
{
    Serial.begin(115200);
    delay(1000);

    log_msg(3, "====================================");
    log_msg(3, "ESP32-S3 System Monitor v2.0");
    log_msg(3, "====================================");

    lvgl_mutex = xSemaphoreCreateMutex();
    if (lvgl_mutex == NULL) {
        log_msg(1, "Failed to create LVGL mutex");
        while (1) delay(1000);
    }

    init_display();
    touch_init();   // I2C touch: SDA=16, SCL=15, RST=18, INT=17
    init_lvgl();
    ui_init();  // Loads UI with Screen1 + Screen2

    // ── Apply dark theme styling after ui_init ──────────────────────────
    // Screen backgrounds: pure black
    lv_obj_set_style_bg_color(ui_Screen1, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ui_Screen2, lv_color_hex(0x000000), LV_PART_MAIN);

    // Panel colors: very dark grey (#111111) with slight red border
    lv_color_t panel_bg  = lv_color_hex(0x111111);
    lv_color_t panel_brd = lv_color_hex(0x3a0000);

    lv_obj_t* panels[] = {ui_Panel1, ui_Panel2, ui_Panel3, ui_Panel4, ui_Panel5};
    for (int i = 0; i < 5; i++) {
        lv_obj_set_style_bg_color(panels[i], panel_bg, LV_PART_MAIN);
        lv_obj_set_style_border_color(panels[i], panel_brd, LV_PART_MAIN);
        lv_obj_set_style_border_width(panels[i], 1, LV_PART_MAIN);
        lv_obj_set_style_radius(panels[i], 8, LV_PART_MAIN);
    }

    // All labels: white text
    lv_color_t text_white = lv_color_hex(0xFFFFFF);
    lv_color_t text_red   = lv_color_hex(0xFF3300);
    lv_obj_t* white_labels[] = {ui_Label1, ui_Label3, ui_CPU_, ui_Label4, ui_HDD1};
    for (int i = 0; i < 5; i++) {
        lv_obj_set_style_text_color(white_labels[i], text_white, LV_PART_MAIN);
    }
    lv_obj_t* red_labels[] = {ui_TEMP, ui_CLOCK, ui_TEMP1, ui_CLOCK1, ui_TEMP3, ui_HDD2};
    for (int i = 0; i < 6; i++) {
        lv_obj_set_style_text_color(red_labels[i], text_red, LV_PART_MAIN);
    }

    // Bars: dark track, red indicator
    lv_obj_t* bars[] = {ui_Bar1, ui_Bar2, ui_Bar3, ui_Bar4, ui_Bar5};
    for (int i = 0; i < 5; i++) {
        lv_obj_set_style_bg_color(bars[i], lv_color_hex(0x2a0000), LV_PART_MAIN);
        lv_obj_set_style_bg_color(bars[i], lv_color_hex(0xFF2200), LV_PART_INDICATOR);
    }
    // ───────────────────────────────────────────────────────────────────

    // Hardware timer for LVGL ticks
    hw_timer_t *timer = timerBegin(0, 80, true);
    timerAttachInterrupt(timer, &lvgl_tick_cb, true);
    timerAlarmWrite(timer, 1000 * LV_TICK_PERIOD_MS, true);
    timerAlarmEnable(timer);

    log_msg(3, "Display and LVGL ready");

    if (!init_wifi()) {
        log_msg(2, "WiFi failed, running in offline mode");
    }
    wifi_connected = (WiFi.status() == WL_CONNECTED);

    // UDP task on Core 0
    xTaskCreatePinnedToCore(udp_server_task, "UDP Server",
        UDP_TASK_STACK_SIZE, NULL, UDP_TASK_PRIORITY, NULL, 0);

    // LVGL task on Core 1
    xTaskCreatePinnedToCore(lvgl_handler_task, "LVGL Handler",
        LVGL_TASK_STACK_SIZE, NULL, LVGL_TASK_PRIORITY, NULL, 1);

    log_msg(3, "All tasks started. Listening on UDP port %d", SERVER_PORT);
}

// ==================== LOOP ====================
void loop()
{
    static uint32_t last_wifi_check = 0;
    uint32_t now = millis();

    if (now - last_wifi_check > 10000) {
        last_wifi_check = now;
        wifi_connected = (WiFi.status() == WL_CONNECTED);
        if (!wifi_connected) {
            log_msg(2, "WiFi disconnected, reconnecting...");
            WiFi.reconnect();
        } else {
            log_msg(4, "WiFi OK - RSSI: %d dBm", WiFi.RSSI());
        }
    }

    delay(100);
}
