/*
 * =============================================================================
 * FIRMWARE ESP32-CAM (AI-Thinker) — Cámara IP para NVR casero
 * =============================================================================
 *
 * Qué hace este firmware:
 *   1. Se conecta al WiFi configurado en config.h.
 *   2. Si pierde la conexión, reintenta solo, sin necesidad de reiniciar
 *      manualmente la cámara.
 *   3. Expone un stream MJPEG estable por HTTP en:  http://<ip>/stream
 *      (endpoint 100% compatible con ffmpeg: -f mjpeg -i http://ip/stream)
 *   4. Expone endpoints HTTP para cambiar en caliente:
 *        - resolución       GET /control?var=framesize&val=<0-10>
 *        - calidad JPEG     GET /control?var=quality&val=<0-63>
 *        - FPS objetivo     GET /control?var=fps&val=<1-25>
 *        - flash / LED      GET /control?var=led&val=<0|1>
 *   5. Publica el dispositivo por mDNS (http://camara1.local/).
 *   6. Protege el stream con usuario/clave (HTTP Basic Auth), opcional.
 *   7. Watchdog por software: si el loop principal se cuelga, se reinicia solo.
 *
 * Librerías necesarias (Arduino IDE → Administrador de bibliotecas / Boards):
 *   - Paquete de placas "esp32" de Espressif (>= 2.0.x), que incluye:
 *       esp_camera.h, WiFi.h, ESPmDNS.h, esp_http_server.h, esp_task_wdt.h
 *
 * Selección de placa en Arduino IDE:
 *   Board: "AI Thinker ESP32-CAM"
 *   Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"
 *   PSRAM: "Enabled"
 *
 * =============================================================================
 */

#include "esp_camera.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include "esp_http_server.h"
#include "esp_task_wdt.h"
#include "config.h"

// -----------------------------------------------------------------------------
// Estado global de configuración en caliente (modificable vía /control)
// -----------------------------------------------------------------------------
static int  g_target_fps   = DEFAULT_FPS;
static bool g_led_state    = false;

// Handle del servidor HTTP
static httpd_handle_t stream_httpd = NULL;

// -----------------------------------------------------------------------------
// Utilidad: autenticación HTTP básica (si STREAM_AUTH_ENABLED == true)
// -----------------------------------------------------------------------------
static bool check_basic_auth(httpd_req_t *req) {
  if (!STREAM_AUTH_ENABLED) return true;

  char auth_header[128] = {0};
  if (httpd_req_get_hdr_value_str(req, "Authorization", auth_header, sizeof(auth_header)) != ESP_OK) {
    return false; // no vino header -> no autorizado
  }

  // Construimos el valor esperado "Basic base64(user:pass)"
  String userpass = String(STREAM_USER) + ":" + String(STREAM_PASSWORD);
  String expected = "Basic " + base64Encode(userpass);

  return String(auth_header) == expected;
}

// Encoder base64 simple (sin depender de librerías externas pesadas)
String base64Encode(const String &input) {
  static const char *tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String out;
  int val = 0, valb = -6;
  for (unsigned char c : input) {
    val = (val << 8) + c;
    valb += 8;
    while (valb >= 0) {
      out += tbl[(val >> valb) & 0x3F];
      valb -= 6;
    }
  }
  if (valb > -6) out += tbl[((val << 8) >> (valb + 8)) & 0x3F];
  while (out.length() % 4) out += '=';
  return out;
}

static esp_err_t require_auth_or_reject(httpd_req_t *req) {
  if (!check_basic_auth(req)) {
    httpd_resp_set_status(req, "401 Unauthorized");
    httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"ESP32-CAM\"");
    httpd_resp_send(req, "Unauthorized", HTTPD_RESP_USE_STRLEN);
    return ESP_FAIL;
  }
  return ESP_OK;
}

// -----------------------------------------------------------------------------
// Handler: /stream  → MJPEG multipart, consumible directamente por ffmpeg,
// navegadores, VLC, etc.
// -----------------------------------------------------------------------------
#define PART_BOUNDARY "123456789000000000000987654321"
static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char *STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char *STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

static esp_err_t stream_handler(httpd_req_t *req) {
  if (require_auth_or_reject(req) != ESP_OK) return ESP_FAIL;

  camera_fb_t *fb = NULL;
  esp_err_t res = ESP_OK;
  char part_buf[64];

  res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  if (res != ESP_OK) return res;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

  // Control de FPS: espaciamos los frames según g_target_fps
  TickType_t last_frame = xTaskGetTickCount();

  while (true) {
    fb = esp_camera_fb_get();
    if (!fb) {
      Serial.println("[stream] Error: no se pudo capturar frame");
      res = ESP_FAIL;
      break;
    }

    // Enviamos boundary + header + datos del frame JPEG
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
    if (res == ESP_OK) {
      size_t hlen = snprintf(part_buf, sizeof(part_buf), STREAM_PART, fb->len);
      res = httpd_resp_send_chunk(req, part_buf, hlen);
    }
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);

    esp_camera_fb_return(fb);

    if (res != ESP_OK) break; // el cliente cerró la conexión (normal al desconectar VLC/ffmpeg)

    // Alimentamos el watchdog en cada frame para indicar que seguimos vivos
    if (ENABLE_WATCHDOG) esp_task_wdt_reset();

    // Limitador de FPS: si vamos más rápido que g_target_fps, esperamos
    if (g_target_fps > 0) {
      TickType_t min_ticks = pdMS_TO_TICKS(1000 / g_target_fps);
      TickType_t elapsed = xTaskGetTickCount() - last_frame;
      if (elapsed < min_ticks) vTaskDelay(min_ticks - elapsed);
      last_frame = xTaskGetTickCount();
    }
  }
  return res;
}

// -----------------------------------------------------------------------------
// Handler: /  → página simple de estado (útil para probar desde el navegador)
// -----------------------------------------------------------------------------
static esp_err_t index_handler(httpd_req_t *req) {
  if (require_auth_or_reject(req) != ESP_OK) return ESP_FAIL;

  httpd_resp_set_type(req, "text/html");
  char html[512];
  snprintf(html, sizeof(html),
    "<html><body style='font-family:sans-serif;background:#111;color:#eee'>"
    "<h2>%s — ESP32-CAM</h2>"
    "<p>Stream MJPEG: <a style='color:#4af' href='/stream'>/stream</a></p>"
    "<p>FPS objetivo: %d</p>"
    "<img src='/stream' style='max-width:100%%;border:2px solid #333'/>"
    "</body></html>",
    DEVICE_HOSTNAME, g_target_fps);
  return httpd_resp_send(req, html, HTTPD_RESP_USE_STRLEN);
}

// -----------------------------------------------------------------------------
// Handler: /control  → cambia parámetros en caliente
//   /control?var=framesize&val=6   (ver tabla de framesize más abajo)
//   /control?var=quality&val=12
//   /control?var=fps&val=10
//   /control?var=led&val=1
// -----------------------------------------------------------------------------
static esp_err_t control_handler(httpd_req_t *req) {
  if (require_auth_or_reject(req) != ESP_OK) return ESP_FAIL;

  char query[100];
  char var[32] = {0};
  char valStr[32] = {0};

  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK) {
    httpd_resp_send_500(req);
    return ESP_FAIL;
  }
  httpd_query_key_value(query, "var", var, sizeof(var));
  httpd_query_key_value(query, "val", valStr, sizeof(valStr));
  int val = atoi(valStr);

  sensor_t *s = esp_camera_sensor_get();
  esp_err_t res = ESP_OK;

  if (!strcmp(var, "framesize")) {
    // Tabla resumida de framesize_t más usados:
    // 0=QQVGA 5=QVGA 8=VGA(640x480) 9=SVGA(800x600) 10=XGA(1024x768) 13=UXGA(1600x1200)
    s->set_framesize(s, (framesize_t)val);
  } else if (!strcmp(var, "quality")) {
    s->set_quality(s, val); // 0(mejor)-63(peor)
  } else if (!strcmp(var, "fps")) {
    g_target_fps = constrain(val, 1, 25);
  } else if (!strcmp(var, "led")) {
    g_led_state = (val == 1);
    digitalWrite(FLASH_LED_GPIO, g_led_state ? HIGH : LOW);
  } else {
    res = ESP_FAIL;
  }

  if (res == ESP_OK) {
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_send(req, "OK", HTTPD_RESP_USE_STRLEN);
  } else {
    httpd_resp_send_500(req);
  }
  return res;
}

// -----------------------------------------------------------------------------
// Handler: /status → JSON simple de estado (para el panel web / health checks)
// -----------------------------------------------------------------------------
static esp_err_t status_handler(httpd_req_t *req) {
  if (require_auth_or_reject(req) != ESP_OK) return ESP_FAIL;

  sensor_t *s = esp_camera_sensor_get();
  char json[256];
  snprintf(json, sizeof(json),
    "{\"hostname\":\"%s\",\"fps\":%d,\"framesize\":%d,\"quality\":%d,"
    "\"led\":%s,\"rssi\":%d,\"free_heap\":%u,\"uptime_s\":%lu}",
    DEVICE_HOSTNAME, g_target_fps, s->status.framesize, s->status.quality,
    g_led_state ? "true" : "false", WiFi.RSSI(), ESP.getFreeHeap(), millis() / 1000);

  httpd_resp_set_type(req, "application/json");
  return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

// -----------------------------------------------------------------------------
// Arranca el servidor HTTP con todas las rutas
// -----------------------------------------------------------------------------
static void start_camera_server() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 80;
  config.ctrl_port = 32768;
  config.max_uri_handlers = 8;
  // Stack más grande porque el handler de stream mantiene la conexión abierta
  config.stack_size = 8192;

  httpd_uri_t stream_uri  = { "/stream",  HTTP_GET, stream_handler,  NULL };
  httpd_uri_t index_uri   = { "/",        HTTP_GET, index_handler,   NULL };
  httpd_uri_t control_uri = { "/control", HTTP_GET, control_handler, NULL };
  httpd_uri_t status_uri  = { "/status",  HTTP_GET, status_handler,  NULL };

  if (httpd_start(&stream_httpd, &config) == ESP_OK) {
    httpd_register_uri_handler(stream_httpd, &index_uri);
    httpd_register_uri_handler(stream_httpd, &stream_uri);
    httpd_register_uri_handler(stream_httpd, &control_uri);
    httpd_register_uri_handler(stream_httpd, &status_uri);
    Serial.println("[http] Servidor iniciado");
  } else {
    Serial.println("[http] ERROR al iniciar servidor HTTP");
  }
}

// -----------------------------------------------------------------------------
// Inicializa el sensor de cámara (OV2640) con los parámetros de config.h
// -----------------------------------------------------------------------------
static bool init_camera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  // Si hay PSRAM disponible, usamos buffers más grandes y mejor calidad
  if (psramFound()) {
    config.frame_size = DEFAULT_FRAMESIZE;
    config.jpeg_quality = DEFAULT_JPEG_QUALITY;
    config.fb_count = 2;             // doble buffer -> stream más fluido
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_LATEST; // siempre el frame más reciente
  } else {
    config.frame_size = FRAMESIZE_VGA; // fallback conservador sin PSRAM
    config.jpeg_quality = 15;
    config.fb_count = 1;
    config.fb_location = CAMERA_FB_IN_DRAM;
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("[camera] ERROR init 0x%x\n", err);
    return false;
  }
  Serial.println("[camera] Inicializada correctamente");
  return true;
}

// -----------------------------------------------------------------------------
// Conecta al WiFi. Bloquea hasta WIFI_CONNECT_TIMEOUT_MS en el primer intento;
// luego la reconexión se maneja en background desde el loop().
// -----------------------------------------------------------------------------
static void connect_wifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false); // deshabilita el ahorro de energía WiFi -> stream más estable

#if USE_STATIC_IP
  IPAddress ip(STATIC_IP);
  IPAddress gw(STATIC_GATEWAY);
  IPAddress sn(STATIC_SUBNET);
  IPAddress dns(STATIC_DNS);
  WiFi.config(ip, gw, sn, dns);
#endif

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.printf("[wifi] Conectando a %s", WIFI_SSID);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS) {
    delay(400);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n[wifi] Conectado. IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\n[wifi] No se pudo conectar en el tiempo esperado, se seguirá reintentando en background.");
  }
}

// -----------------------------------------------------------------------------
// setup()
// -----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(false);
  Serial.println("\n\n=== Firmware NVR ESP32-CAM iniciando ===");

  pinMode(FLASH_LED_GPIO, OUTPUT);
  digitalWrite(FLASH_LED_GPIO, LOW);

  if (ENABLE_WATCHDOG) {
    esp_task_wdt_init(WATCHDOG_TIMEOUT_S, true); // true = reinicia el chip si se dispara
    esp_task_wdt_add(NULL);
  }

  if (!init_camera()) {
    Serial.println("[fatal] No se pudo iniciar la cámara. Reiniciando en 5s...");
    delay(5000);
    ESP.restart();
  }

  connect_wifi();

  // mDNS: permite acceder como http://camara1.local/ en vez de por IP
  if (MDNS.begin(DEVICE_HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("[mdns] Publicado como http://%s.local/\n", DEVICE_HOSTNAME);
  }

  start_camera_server();
  Serial.println("=== Listo. Stream disponible en /stream ===");
}

// -----------------------------------------------------------------------------
// loop() — se encarga de la reconexión automática de WiFi y de alimentar
// el watchdog general (el del stream se alimenta dentro del handler)
// -----------------------------------------------------------------------------
void loop() {
  static unsigned long last_check = 0;

  if (ENABLE_WATCHDOG) esp_task_wdt_reset();

  if (WiFi.status() != WL_CONNECTED) {
    if (millis() - last_check > WIFI_RECONNECT_INTERVAL_MS) {
      Serial.println("[wifi] Conexión perdida. Reintentando...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      last_check = millis();
    }
  }

  delay(200);
}
