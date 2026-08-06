#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <lvgl.h>
#include <Arduino_GFX_Library.h>

#include "config.h"
#include "browser.h"
#include "sample_page.h"

#if USE_SD
#include <SD.h>
#include <SD_MMC.h>
#include <SPI.h>
#endif

#define LCD_CS   45
#define LCD_SCLK 47
#define LCD_D0   21
#define LCD_D1   48
#define LCD_D2   40
#define LCD_D3   39
#define LCD_BL   1

#define TOUCH_ADDR 0x3B
#define TOUCH_SDA  4
#define TOUCH_SCL  8
#define MAX_TOUCH_NUM 1

Arduino_ESP32QSPI *bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCLK, LCD_D0, LCD_D1, LCD_D2, LCD_D3);
Arduino_GFX *g = new Arduino_AXS15231B(bus, -1, 0, false, 320, 480);

Browser browser;

bool get_touch_point(uint16_t &x, uint16_t &y) {
    uint8_t data[MAX_TOUCH_NUM * 6 + 2] = {0};
    const uint8_t read_cmd[11] = {
        0xb5, 0xab, 0xa5, 0x5a, 0x00, 0x00,
        (uint8_t)((MAX_TOUCH_NUM * 6 + 2) >> 8),
        (uint8_t)((MAX_TOUCH_NUM * 6 + 2) & 0xff),
        0x00, 0x00, 0x00
    };
    Wire.beginTransmission(TOUCH_ADDR);
    Wire.write(read_cmd, 11);
    if (Wire.endTransmission() != 0) return false;
    if (Wire.requestFrom(TOUCH_ADDR, sizeof(data)) != sizeof(data)) return false;
    for (int i = 0; i < sizeof(data); i++) data[i] = Wire.read();
    if (data[1] > 0 && data[1] <= MAX_TOUCH_NUM) {
        uint16_t rawX = ((data[2] & 0x0F) << 8) | data[3];
        uint16_t rawY = ((data[4] & 0x0F) << 8) | data[5];
        if (rawX > 500 || rawY > 500) return false;
        x = rawX;
        y = rawY;
        return true;
    }
    return false;
}

void touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data) {
    uint16_t x, y;
    if (get_touch_point(x, y)) {
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static int flush_dbg = 0;
void my_disp_flush(lv_display_t *display, const lv_area_t *area, uint8_t *px_map) {
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    if (flush_dbg < 2) {
        uint16_t *px = (uint16_t *)px_map;
        uint32_t total = w * h;
        Serial.printf("[flush] area=(%ld,%ld)-(%ld,%ld) %lux%lu\n", (long)area->x1, (long)area->y1, (long)area->x2, (long)area->y2, (unsigned long)w, (unsigned long)h);
        for (int y = 0; y < (int)h && y < 480; y += 40) {
            uint32_t off = y * w;
            if (off + 4 < total) {
                Serial.printf("  y=%d: ", y);
                for (int i = 0; i < 4; i++) Serial.printf("0x%04X ", px[off + i]);
                Serial.println();
            }
        }
        flush_dbg++;
    }
    // Bypass draw16bitRGBBitmap — send directly to bus like fillScreen does
    bus->beginWrite();
    bus->writeC8D16D16(0x2A, area->x1, area->x2); // CASET
    bus->writeC8D16D16(0x2B, area->y1, area->y2); // RASET
    bus->writeCommand(0x2C); // RAMWR
    bus->writePixels((uint16_t *)px_map, w * h);
    bus->endWrite();
    lv_display_flush_ready(display);
}

bool init_sd() {
#if USE_SD
#if SD_USE_MMC
    SD_MMC.setPins(SD_MMC_CLK, SD_MMC_CMD, SD_MMC_D0);
    if (!SD_MMC.begin("/sdcard", true)) {
        Serial.println("SD_MMC init FAILED");
        return false;
    }
    Serial.printf("SD_MMC OK, %llu MB\n", SD_MMC.cardSize() / (1024 * 1024));
    return true;
#else
    SPI.begin(SD_SPI_SCK, SD_SPI_MISO, SD_SPI_MOSI, SD_SPI_CS);
    if (!SD.begin(SD_SPI_CS)) {
        Serial.println("SD (SPI) init FAILED");
        return false;
    }
    Serial.printf("SD (SPI) OK, %llu MB\n", SD.cardSize() / (1024 * 1024));
    return true;
#endif
#else
    return false;
#endif
}

static std::string trim_str(std::string s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

static std::string lower_str(std::string s) {
    for (auto &c : s)
        if (c >= 'A' && c <= 'Z') c += 32;
    return s;
}

// Lee la configuracion de WiFi desde la microSD.
bool read_wifi_from_sd(std::string &ssid, std::string &pass) {
#if USE_SD
    File f = SD_USE_MMC ? SD_MMC.open(SD_WIFI_FILE) : SD.open(SD_WIFI_FILE);
    if (!f) return false;
    std::string line;
    while (f.available()) {
        char c = f.read();
        if (c == '\n') {
            std::string t = trim_str(line);
            line.clear();
            if (t.empty() || t[0] == '#') continue;
            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;
            std::string k = lower_str(trim_str(t.substr(0, eq)));
            std::string v = trim_str(t.substr(eq + 1));
            if (k == "ssid") ssid = v;
            else if (k == "pass" || k == "password") pass = v;
        } else if (c != '\r') {
            line += c;
        }
    }
    f.close();
    return !ssid.empty() || !pass.empty();
#else
    (void)ssid; (void)pass;
    return false;
#endif
}

// Lee la configuracion general del navegador desde la microSD (config.txt).
bool read_browser_config_from_sd(std::string &homepage) {
#if USE_SD
    File f = SD_USE_MMC ? SD_MMC.open(SD_CONFIG_FILE) : SD.open(SD_CONFIG_FILE);
    if (!f) return false;
    std::string line;
    while (f.available()) {
        char c = f.read();
        if (c == '\n') {
            std::string t = trim_str(line);
            line.clear();
            if (t.empty() || t[0] == '#') continue;
            size_t eq = t.find('=');
            if (eq == std::string::npos) continue;
            std::string k = lower_str(trim_str(t.substr(0, eq)));
            std::string v = trim_str(t.substr(eq + 1));
            if (k == "homepage" || k == "url" || k == "start") homepage = v;
        } else if (c != '\r') {
            line += c;
        }
    }
    f.close();
    return !homepage.empty();
#else
    (void)homepage;
    return false;
#endif
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("=== Navegador Retro ESP32 ===");

    lv_init();

    pinMode(LCD_BL, OUTPUT);
    digitalWrite(LCD_BL, HIGH);

    if (!g->begin()) {
        Serial.println("Display init FAILED");
        while (1) delay(1000);
    }
    g->setRotation(0);

    // Set COLMOD to RGB565 (0x55) — AXS15231B init doesn't include it
    bus->beginWrite();
    bus->writeCommand(0x3A);
    bus->write(0x55);
    bus->endWrite();
    delay(10);

    g->fillScreen(RGB565_BLACK);
    delay(500);
    // Color test - fill entire screen with each color
    g->fillScreen(0xF800);  // Red
    delay(1500);
    g->fillScreen(0x07E0);  // Green
    delay(1500);
    g->fillScreen(0x001F);  // Blue
    delay(1500);
    g->fillScreen(0xFFFF);  // White
    delay(1500);
    g->fillScreen(0x0000);  // Black
    delay(1500);
    g->fillScreen(0xC618);  // Grey
    delay(1500);
    Serial.println("Display OK");

    Wire.begin(TOUCH_SDA, TOUCH_SCL);
    Wire.setClock(400000);
    Serial.println("Touch OK");

    lv_display_t *disp = lv_display_create(320, 480);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, my_disp_flush);

    uint32_t buf_size = 320 * 480 * 2;
    uint8_t *buf = (uint8_t *)ps_malloc(buf_size);
    if (!buf) {
        Serial.println("PSRAM alloc failed, trying internal RAM (partial)");
        buf_size = 320 * 40 * 2;
        buf = (uint8_t *)malloc(buf_size);
        lv_display_set_buffers(disp, buf, NULL, buf_size, LV_DISPLAY_RENDER_MODE_PARTIAL);
    } else {
        lv_display_set_buffers(disp, buf, NULL, buf_size, LV_DISPLAY_RENDER_MODE_FULL);
    }

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch_read_cb);

    browser.begin(lv_screen_active());

    std::string wifi_ssid = WIFI_SSID;
    std::string wifi_pass = WIFI_PASS;
    std::string start_url = START_URL;
    std::string homepage = "";
    bool page_from_sd = false;
    bool wifi_conf_from_sd = false;
    bool browser_conf_from_sd = false;

    if (init_sd()) {
        // 1. Intentamos leer la configuracion del navegador desde la SD (config.txt)
        browser_conf_from_sd = read_browser_config_from_sd(homepage);

        // 2. Determinamos que cargar al inicio
        std::string start_file = SD_START_FILE;
        bool is_remote = false;

        if (browser_conf_from_sd) {
            Serial.printf("Configuracion del navegador leida desde %s\n", SD_CONFIG_FILE);
            // Si empieza por http:// o https://, asumimos que es una direccion remota
            if (homepage.rfind("http://", 0) == 0 || homepage.rfind("https://", 0) == 0) {
                is_remote = true;
                start_url = homepage;
            } else {
                start_file = homepage;
            }
        }

        if (!is_remote) {
            page_from_sd = browser.load_file(start_file.c_str());
            if (page_from_sd) {
                Serial.printf("Pagina de inicio local cargada desde SD: %s\n", start_file.c_str());
            }
        }

        // 3. Intentamos leer la configuracion WiFi desde la SD (wifi.txt)
        wifi_conf_from_sd = read_wifi_from_sd(wifi_ssid, wifi_pass);
        if (wifi_conf_from_sd) {
            Serial.printf("Configuracion WiFi leida desde %s\n", SD_WIFI_FILE);
        }
    }

    // Conectamos WiFi si tenemos credenciales validas (de la SD o compiladas)
    if (!wifi_ssid.empty() && wifi_ssid != "TU_SSID") {
        WiFi.mode(WIFI_STA);
        WiFi.begin(wifi_ssid.c_str(), wifi_pass.c_str());
        if (page_from_sd) {
            Serial.println("WiFi conectandose en segundo plano...");
        } else {
            Serial.print("Conectando WiFi ");
            unsigned long t0 = millis();
            while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
                delay(300);
                Serial.print(".");
            }
            if (WiFi.status() == WL_CONNECTED) {
                // Conectado, pero mostraremos algo de demo primero o iremos a la URL
                // browser.navigate("https://news.ycombinator.com");
                browser.load_tlv(SAMPLE_TLV, sizeof(SAMPLE_TLV), "file://demo");
            } else {
                Serial.println("No se pudo conectar al WiFi. Mostrando offline demo.");
                // Mostrar demo offline
                browser.load_tlv(SAMPLE_TLV, sizeof(SAMPLE_TLV), "file://demo");
            }
        }
    } else if (!page_from_sd) {
        Serial.println("\nSin credenciales de WiFi y sin pagina local. Cargando pagina demo.");
        browser.load_tlv(SAMPLE_TLV, sizeof(SAMPLE_TLV), "file://demo");
    }

    Serial.println("=== Listo ===");
}

void loop() {
    static uint32_t last_tick = millis();
    uint32_t now = millis();
    lv_tick_inc(now - last_tick);
    last_tick = now;

    lv_timer_handler();
    browser.tick();
}
