/*
 * config.h
 * ---------------------------------------------------------------------------
 * Parámetros de configuración del firmware ESP32-CAM.
 * Editar SOLO este archivo para adaptar el firmware a tu red / cámara.
 * NO subir este archivo con credenciales reales a un repositorio público.
 * ---------------------------------------------------------------------------
 */

#ifndef CONFIG_H
#define CONFIG_H

// ---------------------------------------------------------------------------
// WiFi
// ---------------------------------------------------------------------------
#define WIFI_SSID        "fh_444f08"
#define WIFI_PASSWORD    "wlanbbb0f7"

// Nombre que usará esta cámara en la red (mDNS). Quedará accesible como
// http://camara1.local/  además de por IP.
#define DEVICE_HOSTNAME  "camara1"

// Si querés IP fija (recomendado para NVR), configurala acá.
// Dejar en false para usar DHCP normal.
#define USE_STATIC_IP    false
#define STATIC_IP        192,168,1,50
#define STATIC_GATEWAY   192,168,1,1
#define STATIC_SUBNET    255,255,255,0
#define STATIC_DNS       192,168,1,1

// ---------------------------------------------------------------------------
// Autenticación básica del stream (usuario/clave HTTP)
// ---------------------------------------------------------------------------
#define STREAM_AUTH_ENABLED  true
#define STREAM_USER          "admin"
#define STREAM_PASSWORD      "agustin"

// ---------------------------------------------------------------------------
// Parámetros de cámara por defecto (se pueden cambiar en caliente vía HTTP,
// ver esp32cam.ino → sección "Endpoints de control")
// ---------------------------------------------------------------------------

// Resolución inicial. Ver tabla completa de opciones en esp32cam.ino
// FRAMESIZE_VGA (640x480) | FRAMESIZE_SVGA (800x600, recomendado)
// FRAMESIZE_XGA (1024x768) | FRAMESIZE_UXGA (1600x1200)
#define DEFAULT_FRAMESIZE    FRAMESIZE_SVGA

// Calidad JPEG: 10-12 = buena calidad/tamaño razonable. Rango válido 0-63
// (0 = máxima calidad / mayor peso, 63 = mínima calidad / menor peso)
#define DEFAULT_JPEG_QUALITY 12

// FPS objetivo del stream MJPEG (limitado por software, ver loop de streaming)
#define DEFAULT_FPS          10

// ---------------------------------------------------------------------------
// Reconexión WiFi
// ---------------------------------------------------------------------------
#define WIFI_RECONNECT_INTERVAL_MS   5000   // reintento cada 5s si se cae el WiFi
#define WIFI_CONNECT_TIMEOUT_MS      15000  // tiempo máximo esperando 1er conexión

// ---------------------------------------------------------------------------
// Watchdog: si la cámara queda colgada, se reinicia sola
// ---------------------------------------------------------------------------
#define ENABLE_WATCHDOG      true
#define WATCHDOG_TIMEOUT_S   30

// ---------------------------------------------------------------------------
// Pines AI-Thinker ESP32-CAM (NO modificar salvo que uses otra placa)
// ---------------------------------------------------------------------------
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// LED flash integrado (GPIO 4). Se puede prender/apagar vía endpoint HTTP.
#define FLASH_LED_GPIO     4

#endif // CONFIG_H
