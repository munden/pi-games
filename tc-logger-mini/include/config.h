#pragma once

// ---- Pins (ESP32-S3-DevKitC-1 header, five in a row: GPIO10..14) ----------
// MAX31856 and the microSD module share one SPI bus; each has its own CS.
#define PIN_TC_CS   10
#define PIN_MOSI    11   // MAX31856 "SDI", SD "DI"/"MOSI"
#define PIN_SCK     12
#define PIN_MISO    13   // MAX31856 "SDO", SD "DO"/"MISO"
#define PIN_SD_CS   14

// ---- Measurement ----------------------------------------------------------
#define TC_TYPE             MAX31856_TCTYPE_T  // T is best for 0-60 C; K = MAX31856_TCTYPE_K
#define MAINS_FILTER        MAX31856_NOISE_FILTER_60HZ  // use ..._50HZ outside North America
#define SAMPLE_INTERVAL_S   10                 // log + live-update period

// ---- Logging --------------------------------------------------------------
#define LOG_PATH            "/log.csv"
#define SD_RETRY_MS         30000UL            // how often to retry a missing card
#define SD_SPI_HZ           4000000

// ---- Network --------------------------------------------------------------
#define HOSTNAME            "tc-logger"        // reachable as http://tc-logger.local
#define WIFI_CONNECT_MS     15000UL            // give up and start fallback AP after this
#define AP_SSID             "TC-Logger"
