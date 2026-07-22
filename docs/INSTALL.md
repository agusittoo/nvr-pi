# Guía de instalación paso a paso

## Parte A — Preparar la Raspberry Pi

### A.1 Grabar el sistema operativo

1. Descargar **Raspberry Pi Imager** desde raspberrypi.com/software en tu PC.
2. Insertar la microSD (mínimo 32GB recomendado, aparte del HDD de grabaciones).
3. En Raspberry Pi Imager elegir:
   - **Device**: Raspberry Pi 4
   - **OS**: Raspberry Pi OS Lite (64-bit)
   - **Storage**: tu microSD
4. Antes de grabar, click en el ícono de engranaje (⚙) / "Edit Settings" y configurar:
   - Hostname: `nvr-pi`
   - Habilitar SSH → "Use password authentication" (o tu clave pública si tenés)
   - Usuario y contraseña (ej: usuario `pi`)
   - WiFi: SSID y contraseña de tu red, y el país correcto
   - Zona horaria
5. Grabar y esperar a que termine.

### A.2 Primer arranque y acceso por SSH

1. Insertar la microSD en la Pi, conectar el HDD por USB, conectar corriente.
2. Esperar 1-2 minutos al primer arranque.
3. Desde tu PC/celular en la misma red:
   ```bash
   ssh pi@nvr-pi.local
   ```
   Si `.local` no resuelve, buscar la IP en tu router y usar
   `ssh pi@192.168.1.XX`.

### A.3 Actualizar el sistema

```bash
sudo apt update && sudo apt full-upgrade -y
sudo reboot
```

## Parte B — Preparar el HDD

### B.1 Identificar el disco

```bash
lsblk
```
Buscá el dispositivo del tamaño correcto (ej: `sda`, no `sda1`). **No** uses el
dispositivo de la microSD (normalmente `mmcblk0`).

### B.2 Formatear

```bash
cd ~
git clone <URL-DE-ESTE-REPO> nvr-project
cd nvr-project
chmod +x scripts/*.sh
sudo ./scripts/format_hdd.sh /dev/sda
```

### B.3 Montaje automático (fstab)

```bash
sudo blkid /dev/sda1
```
Copiá el `UUID="..."` que aparece, y editá `/etc/fstab`:

```bash
sudo nano /etc/fstab
```
Agregá al final (reemplazando el UUID real):
```
UUID=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx  /videos  ext4  defaults,noatime,nofail  0  2
```

Creá el punto de montaje y montá:
```bash
sudo mkdir -p /videos
sudo mount -a
df -h /videos   # debe aparecer el HDD montado
```

`nofail` es importante: si algún día arrancás la Pi sin el HDD conectado, el
sistema igual bootea (sin esto se puede quedar colgado en el arranque).

## Parte C — Instalar el sistema NVR

Con el HDD ya montado en `/videos`:

```bash
cd ~/nvr-project
sudo ./scripts/setup.sh
```

Esto instala ffmpeg, MediaMTX, el panel web, los servicios systemd, el
firewall básico, y deja todo habilitado para arrancar solo.

Al finalizar, **editar las credenciales**:
```bash
sudo nano /opt/nvr-web/.env       # WEB_USER / WEB_PASSWORD
```
Y reiniciar el panel:
```bash
sudo systemctl restart nvr-web.service
```

## Parte D — Preparar y subir el firmware al ESP32-CAM

### D.1 Instalar Arduino IDE y el soporte ESP32

1. Descargar Arduino IDE (2.x) desde arduino.cc.
2. Archivo → Preferencias → en "URLs adicionales de gestor de tarjetas" agregar:
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
3. Herramientas → Placa → Gestor de tarjetas → buscar "esp32" (Espressif Systems) → instalar.

### D.2 Conectar el ESP32-CAM para grabar el firmware

El ESP32-CAM no tiene puerto USB propio; se necesita un adaptador FTDI/USB-serial:

| FTDI | ESP32-CAM |
|---|---|
| 5V | 5V |
| GND | GND |
| TX | U0R (RX) |
| RX | U0T (TX) |

Además, unir **GPIO0 a GND** solo durante el modo de grabación del firmware
(esto pone la placa en modo bootloader). Se retira ese puente después de
subir el firmware, antes del uso normal.

### D.3 Editar la configuración

Abrir `firmware/esp32cam/config.h` y completar como mínimo:
```c
#define WIFI_SSID        "TuRed"
#define WIFI_PASSWORD    "TuPassword"
#define DEVICE_HOSTNAME  "camara1"
#define STREAM_PASSWORD  "una_clave_fuerte"
```

### D.4 Configuración de la placa en Arduino IDE

- Board: **AI Thinker ESP32-CAM**
- Upload Speed: 115200
- Partition Scheme: **Huge APP (3MB No OTA/1MB SPIFFS)**
- PSRAM: **Enabled**

### D.5 Subir el firmware

1. Abrir `firmware/esp32cam/esp32cam.ino` (dejar `config.h` en la misma carpeta).
2. Con el puente GPIO0-GND puesto y la placa conectada, presionar el botón
   RESET de la ESP32-CAM justo antes de dar a "Subir" en el IDE.
3. Al terminar de subir, **quitar el puente GPIO0-GND** y volver a resetear.
4. Abrir el Monitor Serie (115200 baudios) y confirmar el mensaje:
   `[wifi] Conectado. IP: 192.168.1.XX`

### D.6 Probar el stream

Desde un navegador o VLC, abrir:
```
http://192.168.1.XX/stream
```
(pedirá usuario/clave si `STREAM_AUTH_ENABLED` está en `true`).

## Parte E — Conectar la cámara al NVR

1. En la Pi, editar `/etc/nvr/camara1.env` con la IP/host real de la cámara:
   ```bash
   sudo nano /etc/nvr/camara1.env
   ```
   ```
   CAMERA_NAME=camara1
   CAMERA_SOURCE_URL=http://admin:tu_clave@192.168.1.XX/stream
   RTSP_TARGET=rtsp://127.0.0.1:8554/camara1
   ```
   (si `STREAM_AUTH_ENABLED` está en `true` en el firmware, hay que incluir
   `usuario:clave@` en la URL como arriba).

2. Reiniciar el servicio de esa cámara:
   ```bash
   sudo systemctl restart ffmpeg-camera@camara1.service
   sudo systemctl status ffmpeg-camera@camara1.service
   ```

3. Verificar que MediaMTX está recibiendo el stream:
   ```bash
   curl -s http://127.0.0.1:9997/v3/paths/list | python3 -m json.tool
   ```
   Debería aparecer `camara1` con `"ready": true`.

4. Abrir el panel web desde el celular:
   ```
   http://<ip-de-la-pi>:8080
   ```

## Parte F — Agregar más cámaras

```bash
sudo ./scripts/add_camera.sh camara3 192.168.1.53
```
Y agregar `camara3` a la lista `CAMERAS=` en `/opt/nvr-web/.env`, luego:
```bash
sudo systemctl restart nvr-web.service
```

## Parte G — Verificación final

```bash
./scripts/health_check.sh
```
Debería mostrar todos los servicios `active`, el HDD montado, y las cámaras
con `ready: true`.
