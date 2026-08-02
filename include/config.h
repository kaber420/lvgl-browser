#pragma once

#define WIFI_SSID  "TU_SSID"
#define WIFI_PASS  "TU_PASS"
#define START_URL  "http://example.com/"

// ===========================================================================
// Tarjeta microSD (lectura directa de HTML, sin servidor local)
// ===========================================================================
#define USE_SD 1                 // 0 para desactivar la SD
#define SD_START_FILE "/index.html"  // pagina que se carga al arrancar por defecto

// WiFi configurable desde la microSD. Crea un archivo "wifi.txt" en la raiz:
//
//     # ejemplo de wifi.txt
//     ssid=MiRedWifi
//     pass=MiClave123
//
// Si el archivo no existe o no tiene ssid, se usan WIFI_SSID/WIFI_PASS.
#define SD_WIFI_FILE "/wifi.txt"

// Configuracion general del navegador desde la microSD. Crea un archivo "config.txt":
//
//     # ejemplo de config.txt
//     homepage=http://example.com/    <- pagina de inicio (URL o archivo local como /index.html)
//
#define SD_CONFIG_FILE "/config.txt"

// ===========================================================================
// JC3248W535: la microSD viene soldada a los pines SPI estandar del ESP32-S3
// (mismos que el ejemplo SD_Test de Arduino, sin modificar nada):
//   CS = 10, MOSI = 11, SCLK = 12, MISO = 13
// El touch es por I2C (SDA=4, SCL=8) y no usa RST/INT, asi que no choca.
// ===========================================================================
#define SD_USE_MMC 0

// Modo SSL/TLS: 0 = Insecure (sin validación de certificados, recomendado para pruebas)
#define SSL_MODE 0

#if SD_USE_MMC
#define SD_MMC_CLK 14
#define SD_MMC_CMD 13
#define SD_MMC_D0  9
#else
#define SD_SPI_CS   10
#define SD_SPI_SCK  12
#define SD_SPI_MOSI 11
#define SD_SPI_MISO 13
#endif
