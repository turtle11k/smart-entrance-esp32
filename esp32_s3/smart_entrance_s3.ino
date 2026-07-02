/*
 * ========================================================
 *  БЛОК УПРАВЛЕНИЯ УМНЫМ ПОДЪЕЗДОМ
 *  Freenove ESP32-S3-WROOM CAM (N16R8) + OV2640
 *  Датчики: DHT22, HC-SR501, MQ-135, WS2811B
 * ========================================================
 *  Порт 80 — API (JSON)
 *  Порт 81 — MJPEG видеопоток (отдельный сервер)
 *
 *  Настройки Arduino IDE:
 *    Board:          ESP32S3 Dev Module
 *    PSRAM:          OPI PSRAM
 *    Flash Size:     16MB (128Mb)
 *    Partition:      Huge APP (3MB No OTA/1MB SPIFFS)
 *    USB CDC On Boot: Enabled
 *    Upload Speed:   921600
 * ========================================================
 */

#include <WiFi.h>
#include <Preferences.h>
#include <FastLED.h>
#include <DHT.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "esp_timer.h"

// ===================== НАСТРОЙКИ Wi-Fi =====================
// AP режим (всегда доступен при первом включении или при ошибке STA)
const char* AP_SSID = "SmartEntrance";
const char* AP_PASS = "12345678";

// STA credentials хранятся в NVS (энергонезависимая память)
Preferences prefs;
String savedSSID = "";
String savedPass = "";
bool isAPMode = true;  // текущий режим

// ===================== ПИНЫ КАМЕРЫ (Freenove ESP32-S3-WROOM) =====================
#define PWDN_GPIO_NUM    -1
#define RESET_GPIO_NUM   -1
#define XCLK_GPIO_NUM    15
#define SIOD_GPIO_NUM     4
#define SIOC_GPIO_NUM     5
#define Y9_GPIO_NUM      16
#define Y8_GPIO_NUM      17
#define Y7_GPIO_NUM      18
#define Y6_GPIO_NUM      12
#define Y5_GPIO_NUM      10
#define Y4_GPIO_NUM       8
#define Y3_GPIO_NUM       9
#define Y2_GPIO_NUM      11
#define VSYNC_GPIO_NUM    6
#define HREF_GPIO_NUM     7
#define PCLK_GPIO_NUM    13

// ===================== ПИНЫ ПЕРИФЕРИИ =====================
// Камера занимает: 4,5,6,7,8,9,10,11,12,13,15,16,17,18
// Свободные:       1,2,3,14,19,20,21,38-48
#define LED_PIN        2   // WS2811B DATA (GPIO48 = встроенный LED, не использовать)
#define NUM_LEDS      31
#define PIN_DHT       47   // DHT22
#define PIN_PIR       14   // HC-SR501
#define PIN_MQ135      1   // MQ-135 (ADC1_CH0 — работает с WiFi)
#define DHTTYPE       DHT22

// ===================== ОБЪЕКТЫ =====================
CRGB leds[NUM_LEDS];
DHT dht(PIN_DHT, DHTTYPE);

httpd_handle_t api_httpd    = NULL;
httpd_handle_t stream_httpd = NULL;

// ===================== СОСТОЯНИЕ =====================
bool    ledOn       = false;
// brightness хранится в эффективных единицах 0-MAX_BRIGHTNESS (физическая яркость FastLED).
// Приложение шлёт значения 0-255, в led_handler() они ремэппятся в эту шкалу.
// Это защита от brown-out: ограничение пикового тока ленты ~1А вместо 1.8А.
const uint8_t MAX_BRIGHTNESS = 128;       // жёсткий потолок физической яркости (50%)
uint8_t brightness  = 64;                  // дефолт = 50% от потолка = 25% от макс возможной
String  colorMode   = "cold";
bool    autoLight   = false;
unsigned long autoTimeout = 60;  // секунды (30, 60, 120, 300, 600)
unsigned long lastMotionTime = 0;
bool lastPirState = false;   // Для детекции фронта LOW→HIGH

// Защита от ложных срабатываний PIR
unsigned long autoEnabledAt = 0;         // момент включения авто-режима
const unsigned long PIR_WARMUP_MS = 30000;    // 30 сек прогрева датчика после старта
const unsigned long AUTO_SETTLE_MS = 3000;    // 3 сек после включения авто-режима игнорируем PIR
unsigned long lastPirEdge = 0;           // момент последнего фронта LOW→HIGH (антидребезг)
const unsigned long PIR_DEBOUNCE_MS = 1000;   // антидребезг — не чаще раза в секунду
const unsigned long PIR_CONFIRM_MS = 100;     // подтверждение HIGH удержанием >=100 мс
                                              // (отсечение коротких ЭМ-наводок от ленты)

// ===================== КОЛЬЦЕВОЙ ЛОГ =====================
#define LOG_SIZE 15
#define LOG_LINE_LEN 80
char logBuffer[LOG_SIZE][LOG_LINE_LEN];
int logIndex = 0;
int logCount = 0;

void espLog(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);

    char line[LOG_LINE_LEN];
    unsigned long sec = millis() / 1000;
    int prefix = snprintf(line, sizeof(line), "[%02lu:%02lu] ",
                          (sec / 60) % 60, sec % 60);
    vsnprintf(line + prefix, sizeof(line) - prefix, fmt, args);
    va_end(args);

    // В Serial
    Serial.println(line);

    // В кольцевой буфер
    strncpy(logBuffer[logIndex], line, LOG_LINE_LEN - 1);
    logBuffer[logIndex][LOG_LINE_LEN - 1] = '\0';
    logIndex = (logIndex + 1) % LOG_SIZE;
    if (logCount < LOG_SIZE) logCount++;
}

// ===================== MJPEG =====================
#define PART_BOUNDARY "123456789000000000000987654321"
static const char* STREAM_CONTENT_TYPE =
    "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* STREAM_BOUNDARY =
    "\r\n--" PART_BOUNDARY "\r\n";
static const char* STREAM_PART =
    "Content-Type: image/jpeg\r\n"
    "Content-Length: %u\r\n"
    "X-Timestamp: %d.%06d\r\n\r\n";

// ===================== ИНИЦИАЛИЗАЦИЯ КАМЕРЫ =====================
void initCamera() {
    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer   = LEDC_TIMER_0;
    config.pin_d0       = Y2_GPIO_NUM;
    config.pin_d1       = Y3_GPIO_NUM;
    config.pin_d2       = Y4_GPIO_NUM;
    config.pin_d3       = Y5_GPIO_NUM;
    config.pin_d4       = Y6_GPIO_NUM;
    config.pin_d5       = Y7_GPIO_NUM;
    config.pin_d6       = Y8_GPIO_NUM;
    config.pin_d7       = Y9_GPIO_NUM;
    config.pin_xclk     = XCLK_GPIO_NUM;
    config.pin_pclk     = PCLK_GPIO_NUM;
    config.pin_vsync    = VSYNC_GPIO_NUM;
    config.pin_href     = HREF_GPIO_NUM;
    config.pin_sccb_sda = SIOD_GPIO_NUM;
    config.pin_sccb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn     = PWDN_GPIO_NUM;
    config.pin_reset    = RESET_GPIO_NUM;
    config.xclk_freq_hz = 20000000;
    config.pixel_format = PIXFORMAT_JPEG;
    config.grab_mode    = CAMERA_GRAB_LATEST;

    // S3 + 8MB OPI PSRAM → оптимизировано для стрима
    if (psramFound()) {
        config.frame_size   = FRAMESIZE_HVGA;   // 480×320 — стабильнее
        config.jpeg_quality = 15;               // Баланс качество/скорость
        config.fb_count     = 2;                // Двойной буфер
        config.fb_location  = CAMERA_FB_IN_PSRAM;
        Serial.println("PSRAM найден — HVGA, quality=15, 2 буфера");
    } else {
        config.frame_size   = FRAMESIZE_CIF;    // 400×296
        config.jpeg_quality = 20;
        config.fb_count     = 1;
        config.fb_location  = CAMERA_FB_IN_DRAM;
        Serial.println("Без PSRAM — CIF");
    }

    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        Serial.printf("Ошибка камеры: 0x%x\n", err);
    } else {
        Serial.println("Камера OV2640 инициализирована");
    }
}

// ===================== ЛЕНТА =====================
CRGB getColorByMode() {
    if (colorMode == "warm")    return CRGB(255, 180, 50);
    if (colorMode == "neutral") return CRGB(255, 255, 200);
    return CRGB(100, 150, 255);
}

void applyLedState() {
    // Плавное включение/выключение для исключения импульсного броска тока,
    // который мог вызывать срабатывание brown-out detection
    if (ledOn) {
        CRGB targetColor = getColorByMode();
        fill_solid(leds, NUM_LEDS, targetColor);
        // Нарастание яркости от 0 до целевой за ~100 мс (32 шага по 3 мс)
        for (uint8_t b = 0; b <= brightness; b += 8) {
            FastLED.setBrightness(b);
            FastLED.show();
            delay(3);
            if (b > 255 - 8) break;  // защита от переполнения uint8_t
        }
        FastLED.setBrightness(brightness);  // финальная установка
        FastLED.show();
    } else {
        // Плавное угасание от текущей яркости до 0
        for (int b = brightness; b >= 0; b -= 8) {
            FastLED.setBrightness((uint8_t)b);
            FastLED.show();
            delay(3);
        }
        fill_solid(leds, NUM_LEDS, CRGB::Black);
        FastLED.setBrightness(0);
        FastLED.show();
    }
}

// ===================== CORS =====================
static void set_cors(httpd_req_t *req) {
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
}

// ==========================================================
//  ПОРТ 81: MJPEG СТРИМ
// ==========================================================
static esp_err_t stream_handler(httpd_req_t *req) {
    camera_fb_t *fb = NULL;
    struct timeval _timestamp;
    esp_err_t res = ESP_OK;
    char part_buf[128];

    res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    if (res != ESP_OK) return res;

    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "X-Framerate", "25");

    espLog("Стрим: клиент подключился");

    unsigned long lastFpsTime = millis();
    int frameCount = 0;

    while (true) {
        fb = esp_camera_fb_get();
        if (!fb) {
            espLog("Стрим: ошибка захвата");
            res = ESP_FAIL;
            break;
        }

        _timestamp = fb->timestamp;
        size_t hlen = snprintf(part_buf, sizeof(part_buf),
                               STREAM_PART, fb->len,
                               _timestamp.tv_sec, _timestamp.tv_usec);

        res = httpd_resp_send_chunk(req, STREAM_BOUNDARY,
                                    strlen(STREAM_BOUNDARY));
        if (res == ESP_OK)
            res = httpd_resp_send_chunk(req, part_buf, hlen);
        if (res == ESP_OK)
            res = httpd_resp_send_chunk(req, (const char*)fb->buf,
                                        fb->len);

        esp_camera_fb_return(fb);
        fb = NULL;

        if (res != ESP_OK) {
            espLog("Стрим: клиент отключился");
            break;
        }

        // FPS лог каждые 10 секунд
        frameCount++;
        if (millis() - lastFpsTime > 10000) {
            float fps = frameCount / ((millis() - lastFpsTime) / 1000.0f);
            espLog("Стрим: %.1f FPS, heap=%lu", fps,
                   (unsigned long)ESP.getFreeHeap());
            frameCount = 0;
            lastFpsTime = millis();
        }

        vTaskDelay(pdMS_TO_TICKS(1));  // Минимальная задержка — быстрее отдача
    }
    return res;
}

// ==========================================================
//  ПОРТ 80: ОДИНОЧНЫЙ КАДР
// ==========================================================
static esp_err_t capture_handler(httpd_req_t *req) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    set_cors(req);
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition",
                       "inline; filename=capture.jpg");
    esp_err_t res = httpd_resp_send(req, (const char*)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    return res;
}

// ==========================================================
//  ТЕМПЕРАТУРА + ВЛАЖНОСТЬ
// ==========================================================
static esp_err_t temperature_handler(httpd_req_t *req) {
    set_cors(req);
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    char buf[128];

    if (isnan(t) || isnan(h)) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"error\":\"DHT read failed\"}", -1);
        return ESP_OK;
    }
    snprintf(buf, sizeof(buf),
             "{\"temperature\":%.1f,\"humidity\":%.1f}", t, h);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, strlen(buf));
}

// ==========================================================
//  КАЧЕСТВО ВОЗДУХА (MQ-135)
//  MQ-135 выдаёт ВЫСОКОЕ напряжение при ЧИСТОМ воздухе
//  и НИЗКОЕ при загрязнённом (обратная логика)
//  На чистом воздухе raw ≈ 1500-3000 (зависит от влажности/температуры)
//  При загрязнении raw растёт ещё выше
//  
//  Калибровка: замерь raw на чистом воздухе у окна — это baseline
//  Качество определяется по ОТКЛОНЕНИЮ от baseline
// ==========================================================
static int airBaseline = 0;       // Базовое значение (чистый воздух)
static bool airCalibrated = false;

static esp_err_t air_handler(httpd_req_t *req) {
    set_cors(req);

    // Среднее из 5 замеров для стабильности
    long sum = 0;
    for (int i = 0; i < 5; i++) {
        sum += analogRead(PIN_MQ135);
        delay(10);
    }
    int raw = sum / 5;
    float voltage = raw * (3.3f / 4095.0f);

    // Автокалибровка: первые 60 секунд запоминаем минимум как baseline
    if (!airCalibrated) {
        if (airBaseline == 0 || raw < airBaseline) {
            airBaseline = raw;
        }
        if (millis() > 60000) {
            airCalibrated = true;
            espLog("MQ-135 калибровка: baseline=%d", airBaseline);
        }
    }

    // PPM оценка относительно baseline
    // Отклонение от базы = загрязнение
    int deviation = raw - airBaseline;
    if (deviation < 0) deviation = 0;

    // Грубая оценка PPM (400 = норма для улицы)
    float ppm = 400.0f + (deviation * 2.0f);

    const char* quality;
    if (deviation < 200)       quality = "good";      // Чистый воздух
    else if (deviation < 500)  quality = "moderate";   // Терпимо
    else                       quality = "poor";       // Плохо

    char buf[192];
    snprintf(buf, sizeof(buf),
             "{\"raw\":%d,\"voltage\":%.2f,\"ppm\":%.0f,\"quality\":\"%s\",\"baseline\":%d}",
             raw, voltage, ppm, quality, airBaseline);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, strlen(buf));
}

// ==========================================================
//  ДВИЖЕНИЕ (PIR)
// ==========================================================
static esp_err_t motion_handler(httpd_req_t *req) {
    set_cors(req);
    bool m = digitalRead(PIN_PIR) == HIGH;
    char buf[32];
    snprintf(buf, sizeof(buf), "{\"motion\":%s}", m ? "true" : "false");
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, strlen(buf));
}

// ==========================================================
//  ЛЕНТА — управление
// ==========================================================
static esp_err_t led_handler(httpd_req_t *req) {
    set_cors(req);

    // Запоминаем состояние до изменений — чтобы понять, надо ли реально
    // обновлять физическую ленту (иначе при каждом запросе /led приложением
    // лента будет «моргать» из-за плавного включения)
    bool prevOn = ledOn;
    uint8_t prevBrightness = brightness;
    String prevMode = colorMode;

    size_t qlen = httpd_req_get_url_query_len(req) + 1;
    if (qlen > 1) {
        char* query = (char*)malloc(qlen);
        if (httpd_req_get_url_query_str(req, query, qlen) == ESP_OK) {
            char val[32];

            // auto и timeout — всегда принимаем
            if (httpd_query_key_value(query, "auto", val, sizeof(val)) == ESP_OK) {
                bool newAuto = (strcmp(val, "on") == 0 || strcmp(val, "1") == 0);
                if (newAuto && !autoLight) {
                    // Переход OFF→ON: запоминаем момент, чтобы игнорировать PIR
                    // первые AUTO_SETTLE_MS — пользователь может быть рядом с устройством
                    autoEnabledAt = millis();
                    lastMotionTime = millis();   // обнуляем счётчик
                    espLog("Авто-режим включён, settle %lu мс", AUTO_SETTLE_MS);
                }
                autoLight = newAuto;
            }
            if (httpd_query_key_value(query, "timeout", val, sizeof(val)) == ESP_OK) {
                unsigned long t = (unsigned long)atoi(val);
                if (t >= 10 && t <= 600) {
                    autoTimeout = t;
                    prefs.begin("wifi", false);
                    prefs.putULong("timeout", autoTimeout);
                    prefs.end();
                    // Сбрасываем счётчик — иначе таймер мог уже истечь
                    // и свет погаснет немедленно при смене 60→30
                    if (ledOn && autoLight) lastMotionTime = millis();
                    espLog("Таймаут авто-света: %lu сек", autoTimeout);
                }
            }

            // state, brightness, mode — только в ручном режиме
            if (!autoLight) {
                if (httpd_query_key_value(query, "state", val, sizeof(val)) == ESP_OK)
                    ledOn = (strcmp(val, "on") == 0 || strcmp(val, "1") == 0);
                if (httpd_query_key_value(query, "brightness", val, sizeof(val)) == ESP_OK) {
                    // Приложение шлёт значения 0-255 (стандартная шкала FastLED).
                    // Ремэппим в 0-MAX_BRIGHTNESS для защиты питания от перегрузки.
                    // Пользователь видит полный ход ползунка в приложении,
                    // физический ток ленты при этом ограничен ~1А.
                    uint16_t requested = (uint16_t)atoi(val);
                    if (requested > 255) requested = 255;
                    brightness = (uint8_t)((requested * MAX_BRIGHTNESS) / 255);
                }
                if (httpd_query_key_value(query, "mode", val, sizeof(val)) == ESP_OK)
                    colorMode = String(val);
            }
        }
        free(query);
    }

    // Применяем к физической ленте ТОЛЬКО при реальном изменении.
    // Это убирает моргание при переключении вкладок в приложении —
    // запрос /led без изменений теперь не дёргает FastLED.
    bool changed = (ledOn != prevOn) ||
                   (brightness != prevBrightness) ||
                   (colorMode != prevMode);
    if (changed) applyLedState();

    char buf[256];
    // Обратный ремэппинг 0-MAX_BRIGHTNESS → 0-255 для приложения,
    // чтобы ползунок в UI отображался корректно
    uint8_t brightnessOut = (uint8_t)((uint16_t)brightness * 255 / MAX_BRIGHTNESS);
    snprintf(buf, sizeof(buf),
             "{\"on\":%s,\"brightness\":%d,\"mode\":\"%s\",\"auto\":%s,\"timeout\":%lu}",
             ledOn ? "true" : "false", brightnessOut,
             colorMode.c_str(), autoLight ? "true" : "false", autoTimeout);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, strlen(buf));
}

// ==========================================================
//  ЛЕНТА — статус
// ==========================================================
static esp_err_t led_status_handler(httpd_req_t *req) {
    set_cors(req);
    char buf[256];
    // Обратный ремэппинг как и в led_handler — приложение видит 0-255
    uint8_t brightnessOut = (uint8_t)((uint16_t)brightness * 255 / MAX_BRIGHTNESS);
    snprintf(buf, sizeof(buf),
             "{\"on\":%s,\"brightness\":%d,\"mode\":\"%s\",\"auto\":%s,\"timeout\":%lu}",
             ledOn ? "true" : "false", brightnessOut,
             colorMode.c_str(), autoLight ? "true" : "false", autoTimeout);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, strlen(buf));
}

// ==========================================================
//  CAPTIVE PORTAL — iOS/Android проверка интернета
//  Без этого iOS не роутит HTTP-трафик через WiFi без интернета
// ==========================================================
static esp_err_t captive_handler(httpd_req_t *req) {
    // iOS проверяет captive.apple.com/hotspot-detect.html
    // Если вернуть "Success" — iOS считает что интернет есть
    const char* response = "<HTML><HEAD><TITLE>Success</TITLE></HEAD>"
                           "<BODY>Success</BODY></HTML>";
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, response, strlen(response));
}

// ==========================================================
//  КОРНЕВАЯ СТРАНИЦА
// ==========================================================
static esp_err_t root_handler(httpd_req_t *req) {
    set_cors(req);
    String ip = isAPMode ? WiFi.softAPIP().toString()
                         : WiFi.localIP().toString();
    char buf[384];
    snprintf(buf, sizeof(buf),
        "{\"device\":\"ESP32-S3\",\"ip\":\"%s\",\"mode\":\"%s\","
        "\"psram\":%s,\"heap\":%lu,\"stream\":\"http://%s:81/stream\"}",
        ip.c_str(), isAPMode ? "ap" : "sta",
        psramFound() ? "true" : "false",
        (unsigned long)ESP.getFreeHeap(), ip.c_str());
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, strlen(buf));
}

// ==========================================================
//  WiFi — СТАТУС
// ==========================================================
static esp_err_t wifi_status_handler(httpd_req_t *req) {
    set_cors(req);

    String ip = isAPMode ? WiFi.softAPIP().toString()
                         : WiFi.localIP().toString();

    char buf[384];
    snprintf(buf, sizeof(buf),
        "{\"mode\":\"%s\","
        "\"ssid\":\"%s\","
        "\"ip\":\"%s\","
        "\"ap_ssid\":\"%s\","
        "\"rssi\":%d,"
        "\"saved_ssid\":\"%s\"}",
        isAPMode ? "ap" : "sta",
        isAPMode ? AP_SSID : savedSSID.c_str(),
        ip.c_str(),
        AP_SSID,
        isAPMode ? 0 : WiFi.RSSI(),
        savedSSID.c_str());

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, buf, strlen(buf));
}

// ==========================================================
//  WiFi — ГЛОБАЛЬНЫЕ РЕЗУЛЬТАТЫ СКАНА
// ==========================================================
volatile bool scanInProgress = false;
volatile bool scanReady = false;
char scanResultJson[1024] = "[]";

void buildScanJson() {
    int n = WiFi.scanComplete();
    if (n <= 0) {
        strcpy(scanResultJson, "[]");
        return;
    }

    int pos = 0;
    scanResultJson[pos++] = '[';

    for (int i = 0; i < n && i < 10 && pos < 900; i++) {
        if (i > 0) scanResultJson[pos++] = ',';
        String ssid = WiFi.SSID(i);
        ssid.replace("\"", "'");
        pos += snprintf(scanResultJson + pos, sizeof(scanResultJson) - pos,
            "{\"ssid\":\"%s\",\"rssi\":%d,\"open\":%s}",
            ssid.c_str(), WiFi.RSSI(i),
            WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false");
    }

    scanResultJson[pos++] = ']';
    scanResultJson[pos] = '\0';

    WiFi.scanDelete();
    Serial.printf("WiFi scan: JSON готов, %d байт\n", pos);
}

// ==========================================================
//  WiFi — ЗАПУСК СКАНА (неблокирующий)
// ==========================================================
static esp_err_t wifi_scan_handler(httpd_req_t *req) {
    set_cors(req);

    if (scanInProgress) {
        // Скан уже идёт — проверяем готовность
        int result = WiFi.scanComplete();
        if (result >= 0) {
            // Готово!
            scanInProgress = false;
            scanReady = true;
            buildScanJson();
            Serial.printf("WiFi scan: завершён, найдено %d сетей\n", result);
            httpd_resp_set_type(req, "application/json");
            return httpd_resp_send(req, scanResultJson, strlen(scanResultJson));
        } else if (result == WIFI_SCAN_RUNNING) {
            // Ещё идёт
            httpd_resp_set_type(req, "application/json");
            return httpd_resp_send(req, "{\"scanning\":true}", -1);
        } else {
            // Ошибка
            scanInProgress = false;
            httpd_resp_set_type(req, "application/json");
            return httpd_resp_send(req, "[]", 2);
        }
    }

    // Запускаем АСИНХРОННЫЙ скан (true = async)
    espLog("WiFi scan: запуск async...");
    WiFi.scanNetworks(true);  // НЕблокирующий!
    scanInProgress = true;
    scanReady = false;

    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, "{\"scanning\":true}", -1);
}

// ==========================================================
//  WiFi — НАСТРОЙКА (подключение к роутеру)
//  GET /wifi/config?ssid=ИмяСети&pass=Пароль
// ==========================================================
static esp_err_t wifi_config_handler(httpd_req_t *req) {
    set_cors(req);

    char ssid[64] = {0};
    char pass[64] = {0};

    size_t qlen = httpd_req_get_url_query_len(req) + 1;
    if (qlen > 1) {
        char* query = (char*)malloc(qlen);
        if (httpd_req_get_url_query_str(req, query, qlen) == ESP_OK) {
            httpd_query_key_value(query, "ssid", ssid, sizeof(ssid));
            httpd_query_key_value(query, "pass", pass, sizeof(pass));
        }
        free(query);
    }

    if (strlen(ssid) == 0) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, "{\"error\":\"SSID is required\"}", -1);
        return ESP_OK;
    }

    Serial.printf("WiFi config: попытка подключения к '%s'\n", ssid);

    // Пробуем подключиться (не сохраняя пока)
    WiFi.mode(WIFI_AP_STA);
    WiFi.begin(ssid, pass);

    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 30) {
        delay(500);
        Serial.print(".");
        attempts++;
    }

    if (WiFi.status() == WL_CONNECTED) {
        // Успех! Сохраняем в NVS
        prefs.begin("wifi", false);
        prefs.putString("ssid", ssid);
        prefs.putString("pass", pass);
        prefs.end();

        savedSSID = String(ssid);
        savedPass = String(pass);
        isAPMode = false;

        String newIP = WiFi.localIP().toString();
        Serial.printf("\nWiFi: подключено к '%s', IP: %s\n", ssid, newIP.c_str());

        char buf[256];
        snprintf(buf, sizeof(buf),
            "{\"success\":true,\"ssid\":\"%s\",\"ip\":\"%s\",\"message\":\"Подключено!\"}",
            ssid, newIP.c_str());
        httpd_resp_set_type(req, "application/json");
        httpd_resp_send(req, buf, strlen(buf));

        // Перезапуск через 2 секунды (чтобы ответ дошёл до клиента)
        delay(2000);
        ESP.restart();
        return ESP_OK;
    } else {
        // Не удалось — возвращаемся в AP
        WiFi.disconnect();
        WiFi.mode(WIFI_AP_STA);
        WiFi.softAP(AP_SSID, AP_PASS);

        Serial.printf("\nWiFi: не удалось подключиться к '%s'\n", ssid);

        char buf[256];
        snprintf(buf, sizeof(buf),
            "{\"success\":false,\"ssid\":\"%s\",\"message\":\"Не удалось подключиться\"}",
            ssid);
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_send(req, buf, strlen(buf));
    }
}

// ==========================================================
//  WiFi — СБРОС (забыть сеть, вернуться в AP)
// ==========================================================
static esp_err_t wifi_reset_handler(httpd_req_t *req) {
    set_cors(req);

    prefs.begin("wifi", false);
    prefs.remove("ssid");
    prefs.remove("pass");
    prefs.end();

    Serial.println("WiFi: credentials удалены, перезагрузка в AP...");

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req,
        "{\"success\":true,\"message\":\"WiFi сброшен. Перезагрузка в режим AP...\"}", -1);

    delay(2000);
    ESP.restart();
    return ESP_OK;
}

// ==========================================================
//  ЛОГ — последние сообщения для отладки
// ==========================================================
static esp_err_t log_handler(httpd_req_t *req) {
    set_cors(req);

    // Выделяем в heap, не на стеке (15 * 84 ≈ 1400 байт)
    char* json = (char*)malloc(1500);
    if (!json) {
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_send(req, "[]", 2);
    }

    int pos = 0;
    json[pos++] = '[';

    int start = (logCount < LOG_SIZE) ? 0 : logIndex;
    for (int i = 0; i < logCount && pos < 1400; i++) {
        int idx = (start + i) % LOG_SIZE;
        if (i > 0) json[pos++] = ',';
        pos += snprintf(json + pos, 1500 - pos, "\"%s\"", logBuffer[idx]);
    }

    json[pos++] = ']';
    json[pos] = '\0';

    httpd_resp_set_type(req, "application/json");
    esp_err_t res = httpd_resp_send(req, json, pos);
    free(json);
    return res;
}

// ==========================================================
//  ЗАПУСК СЕРВЕРОВ
// ==========================================================
void startServers() {
    // ===== Порт 80: API =====
    httpd_config_t api_config = HTTPD_DEFAULT_CONFIG();
    api_config.server_port      = 80;
    api_config.max_uri_handlers = 13;
    api_config.ctrl_port        = 32768;

    if (httpd_start(&api_httpd, &api_config) == ESP_OK) {
        httpd_uri_t uri;

        uri = { .uri = "/",            .method = HTTP_GET,
                .handler = root_handler,        .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/capture",     .method = HTTP_GET,
                .handler = capture_handler,     .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/temperature", .method = HTTP_GET,
                .handler = temperature_handler, .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/air",         .method = HTTP_GET,
                .handler = air_handler,         .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/motion",      .method = HTTP_GET,
                .handler = motion_handler,      .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/led",         .method = HTTP_GET,
                .handler = led_handler,         .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/led/status",  .method = HTTP_GET,
                .handler = led_status_handler,  .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        // WiFi управление
        uri = { .uri = "/wifi/status", .method = HTTP_GET,
                .handler = wifi_status_handler, .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/wifi/scan",   .method = HTTP_GET,
                .handler = wifi_scan_handler,   .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/wifi/config", .method = HTTP_GET,
                .handler = wifi_config_handler, .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/wifi/reset",  .method = HTTP_GET,
                .handler = wifi_reset_handler,  .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        // Captive portal (iOS)
        uri = { .uri = "/hotspot-detect.html", .method = HTTP_GET,
                .handler = captive_handler,     .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        uri = { .uri = "/log",         .method = HTTP_GET,
                .handler = log_handler,         .user_ctx = NULL };
        httpd_register_uri_handler(api_httpd, &uri);

        Serial.println("API-сервер → порт 80 (13 эндпоинтов)");
    }

    // ===== Порт 81: СТРИМ =====
    httpd_config_t stream_config = HTTPD_DEFAULT_CONFIG();
    stream_config.server_port      = 81;
    stream_config.ctrl_port        = 32769;
    stream_config.max_uri_handlers = 2;
    stream_config.stack_size       = 32768;  // 32 КБ — больше запаса для стрима

    if (httpd_start(&stream_httpd, &stream_config) == ESP_OK) {
        httpd_uri_t uri = { .uri = "/stream", .method = HTTP_GET,
                            .handler = stream_handler, .user_ctx = NULL };
        httpd_register_uri_handler(stream_httpd, &uri);

        Serial.println("Стрим-сервер → порт 81");
    }
}

// ===================== SETUP =====================
void setup() {
    Serial.begin(115200);
    delay(500);  // Даём USB-CDC время инициализироваться

    Serial.println("\n=============================");
    Serial.println("  Умный Подъезд — ESP32-S3");
    Serial.println("  Freenove WROOM CAM N16R8");
    Serial.println("=============================");

    // Пины
    pinMode(PIN_PIR, INPUT);
    analogSetAttenuation(ADC_11db);

    // Лента WS2811B
    FastLED.addLeds<WS2811, LED_PIN, GRB>(leds, NUM_LEDS);
    // Чистая инициализация — гарантируем выключенное состояние без всплеска тока
    FastLED.setBrightness(0);
    fill_solid(leds, NUM_LEDS, CRGB::Black);
    FastLED.show();
    Serial.println("LED лента: GPIO2, " + String(NUM_LEDS) + " шт.");

    // DHT22
    dht.begin();
    Serial.println("DHT22: GPIO47");

    // Инфо о памяти
    Serial.printf("PSRAM: %s (%d байт свободно)\n",
                  psramFound() ? "найден" : "нет",
                  ESP.getFreePsram());
    Serial.printf("Heap: %d байт свободно\n", ESP.getFreeHeap());

    // Камера
    initCamera();

    // Wi-Fi: Умный запуск
    // 1. Проверяем NVS на сохранённые credentials
    // 2. Если есть → пробуем STA
    // 3. Если нет или STA не удалось → AP режим
    prefs.begin("wifi", true);  // read-only
    savedSSID = prefs.getString("ssid", "");
    savedPass = prefs.getString("pass", "");
    autoTimeout = prefs.getULong("timeout", 60);
    prefs.end();
    Serial.printf("Таймаут авто-света: %lu сек\n", autoTimeout);

    if (savedSSID.length() > 0) {
        // Есть сохранённая сеть — пробуем подключиться
        Serial.printf("NVS: найдена сеть '%s', подключение...\n", savedSSID.c_str());

        WiFi.mode(WIFI_AP_STA);  // AP+STA чтобы не терять AP пока подключаемся
        WiFi.softAP(AP_SSID, AP_PASS);  // AP на случай если STA не удастся
        WiFi.begin(savedSSID.c_str(), savedPass.c_str());

        int attempts = 0;
        while (WiFi.status() != WL_CONNECTED && attempts < 25) {
            delay(400);
            Serial.print(".");
            attempts++;
        }

        if (WiFi.status() == WL_CONNECTED) {
            isAPMode = false;
            Serial.printf("\nWiFi: STA подключено к '%s'\n", savedSSID.c_str());
            Serial.printf("IP (STA):  http://%s\n", WiFi.localIP().toString().c_str());
            Serial.printf("IP (AP):   http://%s  (всё ещё доступен)\n",
                          WiFi.softAPIP().toString().c_str());
            Serial.printf("Стрим:     http://%s:81/stream\n",
                          WiFi.localIP().toString().c_str());
        } else {
            // STA не удалось — только AP
            WiFi.disconnect();
            WiFi.mode(WIFI_AP_STA);
            WiFi.softAP(AP_SSID, AP_PASS);
            isAPMode = true;
            Serial.printf("\nWiFi: не удалось подключиться к '%s'\n", savedSSID.c_str());
            Serial.printf("Работаю в режиме AP: '%s'\n", AP_SSID);
            Serial.printf("IP: %s\n", WiFi.softAPIP().toString().c_str());
        }
    } else {
        // Нет сохранённой сети — чистый AP
        Serial.println("NVS: нет сохранённой сети");
        WiFi.mode(WIFI_AP_STA);
        WiFi.softAP(AP_SSID, AP_PASS);
        isAPMode = true;
        Serial.printf("WiFi: режим AP '%s'\n", AP_SSID);
        Serial.printf("IP: %s\n", WiFi.softAPIP().toString().c_str());
    }

    startServers();
    espLog("Запуск OK. Heap: %lu, PSRAM: %lu",
           (unsigned long)ESP.getFreeHeap(),
           (unsigned long)ESP.getFreePsram());
}

// ===================== LOOP =====================
void loop() {
    if (autoLight) {
        unsigned long now = millis();
        bool pirNow = digitalRead(PIN_PIR) == HIGH;

        // ==== ДИАГНОСТИКА PIR ====
        // Логируем каждое изменение состояния — поможет понять, как ведёт себя
        // датчик в реальности. После настройки строчку можно закомментировать.
        static bool lastLoggedPir = false;
        static unsigned long lastLogTime = 0;
        if (pirNow != lastLoggedPir) {
            espLog("PIR raw: %s (%lu мс)", pirNow ? "HIGH" : "LOW", now);
            lastLoggedPir = pirNow;
            lastLogTime = now;
        }
        // Каждые 5 сек дамп состояния если PIR держится в одном уровне
        if (now - lastLogTime > 5000) {
            espLog("PIR raw держит: %s уже %lu сек, led=%s, elapsed=%lu",
                   pirNow ? "HIGH" : "LOW",
                   (now - lastLogTime) / 1000,
                   ledOn ? "ON" : "OFF",
                   ledOn ? (now - lastMotionTime) / 1000 : 0);
            lastLogTime = now;
        }
        // ==== /ДИАГНОСТИКА ====

        // Этап 1 — прогрев датчика после старта (30 сек).
        // HC-SR501 калибрует уровень фона и может выдавать ложные HIGH.
        bool inWarmup = (now < PIR_WARMUP_MS);

        // Этап 2 — пользователь только что включил авто-режим (3 сек).
        // Он рядом с устройством, PIR его видит — игнорируем.
        bool inSettle = (now - autoEnabledAt) < AUTO_SETTLE_MS;

        if (inWarmup || inSettle) {
            lastPirState = pirNow;
            delay(50);
            return;
        }

        // Этап 3 — подтверждение HIGH удержанием минимум PIR_CONFIRM_MS.
        // Короткие импульсы от электромагнитных наводок (ток ленты создаёт
        // помехи в проводе PIR) отсекаются — реальное движение даёт уверенный
        // HIGH на 0.5-3 сек, а наводка — короткие всплески <100 мс.
        static unsigned long pirHighSince = 0;
        bool confirmedHigh = false;
        if (pirNow) {
            if (pirHighSince == 0) {
                pirHighSince = now;   // начало возможного движения
            } else if (now - pirHighSince >= PIR_CONFIRM_MS) {
                confirmedHigh = true; // удержание подтвердилось
            }
        } else {
            pirHighSince = 0;          // сброс
        }

        // Детекция фронта на ПОДТВЕРЖДЁННОМ сигнале с антидребезгом
        bool risingEdge = (confirmedHigh && !lastPirState);
        if (risingEdge) {
            if (now - lastPirEdge < PIR_DEBOUNCE_MS) {
                lastPirState = confirmedHigh;
                delay(50);
                return;
            }
            lastPirEdge = now;
        }

        if (confirmedHigh) {
            // Движение есть — держим свет, обновляем таймер
            lastMotionTime = now;
            if (!ledOn) {
                ledOn = true;
                applyLedState();
                espLog("PIR: движение -> свет ВКЛ (таймаут %lu сек)", autoTimeout);
            }
        } else if (ledOn) {
            // Движения нет, свет горит — проверяем таймаут
            unsigned long elapsed = (now - lastMotionTime) / 1000UL;
            if (elapsed >= autoTimeout) {
                ledOn = false;
                applyLedState();
                espLog("PIR: %lu сек без движения -> свет ВЫКЛ", elapsed);
            }
        }

        lastPirState = confirmedHigh;
    }
    delay(50);
}
