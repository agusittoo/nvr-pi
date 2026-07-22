# Solución de problemas comunes

## El ESP32-CAM no se conecta al WiFi

- Verificar que la red sea de **2.4GHz** (el ESP32-CAM no soporta 5GHz).
- Revisar `WIFI_SSID`/`WIFI_PASSWORD` en `config.h` (mayúsculas/tildes cuentan).
- Ver el Monitor Serie a 115200 baudios al arrancar la placa para el mensaje
  exacto de error.
- Fuente de alimentación insuficiente es una causa común de comportamiento
  errático (el WiFi del ESP32 consume picos de ~300mA): usar una fuente de al
  menos 5V/1A dedicada, no el pin 5V de un Arduino u otro microcontrolador.

## El stream se corta o se congela cada tanto

- Confirmar `WiFi.setSleep(false)` está activo (ya viene así en el firmware);
  si se sacó, el modem sleep del WiFi genera cortes intermitentes.
- Revisar la señal WiFi de la cámara: `RSSI` visible en `/status`. Por debajo
  de -75dBm es zona de riesgo; acercar la cámara al router o agregar un AP/repetidor.
- Bajar la resolución/calidad (`framesize`/`quality`) si el 2.4GHz está saturado.

## ffmpeg-camera@camara1.service falla en loop

```bash
journalctl -u ffmpeg-camera@camara1.service -n 50 --no-pager
```
Causas típicas:
- La URL en `/etc/nvr/camara1.env` está mal (probar `curl -v <CAMERA_SOURCE_URL>`
  desde la Pi misma).
- El encoder `h264_v4l2m2m` no está disponible: correr
  `ffmpeg -encoders | grep v4l2m2m`. Si no aparece, revisar que
  `/boot/firmware/config.txt` tenga `dtoverlay=vc4-kms-v3d` y que el sistema
  esté actualizado (`sudo apt full-upgrade`).
- Como alternativa temporal (más CPU, pero funciona en cualquier Pi), se
  puede cambiar `h264_v4l2m2m` por `libx264 -preset ultrafast` en el archivo
  `systemd/ffmpeg-camera@.service` y hacer `sudo systemctl daemon-reload`.

## MediaMTX no graba nada en /videos

- Verificar que `/videos` esté montado: `df -h /videos`.
- Verificar permisos: `ls -la /videos` (debe ser dueño `nvr:nvr`).
- Revisar logs: `journalctl -u mediamtx.service -n 50 --no-pager`.
- Confirmar que el path en `mediamtx.yml` coincide exactamente con el nombre
  usado en `RTSP_TARGET` del `.env` de esa cámara.

## El panel web no carga / da 401 constante

- Confirmar `WEB_USER`/`WEB_PASSWORD` en `/opt/nvr-web/.env`.
- `sudo systemctl status nvr-web.service` y
  `journalctl -u nvr-web.service -n 50 --no-pager` para ver el error real.
- Si cambiaste el `.env`, hace falta reiniciar el servicio para que tome efecto.

## El video en vivo no aparece en el panel (pero MediaMTX sí lo recibe)

- Confirmar que el puerto 8888 (HLS) está permitido en ufw:
  `sudo ufw status`.
- Probar el HLS directamente en el navegador de la PC:
  `http://<ip-pi>:8888/camara1/index.m3u8` (con un reproductor compatible, o
  agregando la extensión "Native HLS Playback" en Chrome de escritorio para
  probar rápido).
- Revisar la consola del navegador (F12) en el celular/PC por errores de CORS
  o de red.

## El disco se llena más rápido de lo esperado

- Revisar bitrate real usado: `journalctl -u ffmpeg-camera@camara1.service`
  no debería mostrar advertencias de bitrate excesivo.
- Bajar `-b:v` en `systemd/ffmpeg-camera@.service` (ej: de 1200k a 800k).
- Confirmar que `nvr-cleanup.timer` está activo:
  `systemctl list-timers | grep nvr-cleanup`.
- Ejecutar manualmente para ver qué hace:
  `sudo /opt/mediamtx/cleanup_old_recordings.sh`

## Temperatura alta / throttling

```bash
vcgencmd measure_temp
vcgencmd get_throttled
```
Si `get_throttled` no devuelve `0x0`, hubo throttling por temperatura o
alimentación. Soluciones: disipador pasivo + ventilación, o fuente de
alimentación oficial de 5V/3A (una fuente débil también causa throttling,
no solo el calor).

## Quiero reiniciar todo desde cero (solo el software, sin perder video)

```bash
sudo systemctl restart mediamtx.service
sudo systemctl restart ffmpeg-camera@camara1.service
sudo systemctl restart ffmpeg-camera@camara2.service
sudo systemctl restart nvr-web.service
```
Esto no borra nada de `/videos`; solo reinicia los procesos.
