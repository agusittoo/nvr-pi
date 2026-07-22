# Arquitectura: análisis y decisión

## 1. Restricción principal: 1 GB de RAM

En una Pi 4 de 1 GB, después del kernel y servicios base de Raspberry Pi OS Lite
quedan disponibles habitualmente **650–750 MB** libres. Esto descarta de entrada
cualquier solución que dependa de bases de datos pesadas, entornos Python con
muchas dependencias cargadas en memoria, o motores de detección de objetos.

## 2. Comparación de alternativas

| Solución | RAM típica | CPU | Multi-cámara | Grabación nativa | Complejidad | Veredicto |
|---|---|---|---|---|---|---|
| **MotionEye** | 150–300 MB (Python/Motion) | Media-alta (detección de movimiento por software) | Sí | Sí | Baja de usar, pero Motion como backend es pesado por cámara | Funciona en Pi 4 1GB con 1 cámara, pero al agregar 2-3 se vuelve inestable en 1GB. Interfaz algo anticuada. |
| **Frigate** | 400–800+ MB (requiere detector, ideal con Coral/GPU) | Alta | Sí | Sí | Media-alta | **Descartado**: pensado para detección de objetos con aceleración dedicada; en 1GB sin Coral es inviable y el propio proyecto recomienda 2GB+ como mínimo. |
| **Shinobi** | 300–600 MB (Node.js + MongoDB) | Media | Sí | Sí | Media | **Descartado**: MongoDB por sí solo puede consumir 150-300MB en reposo; sumado a Node, es demasiado para 1GB. |
| **ZoneMinder** | 300–500 MB (Perl/PHP + MySQL) | Media-alta | Sí | Sí | Alta (histórico, muchas piezas) | **Descartado**: stack LAMP + Perl es pesado y su modelo de análisis de movimiento frame-a-frame consume CPU/RAM por cámara. |
| **Motion (standalone)** | 20–50 MB por cámara | Media | Sí (una instancia por cámara) | Sí | Baja | Viable, liviano, pero su pipeline de grabación y su servidor de streaming son básicos (MJPEG), sin RTSP/HLS moderno ni panel de administración real. |
| **go2rtc** | 15–30 MB | Baja (solo remux si no transcodifica) | Sí | Limitada (no está pensado como grabador NVR, es un "stream router") | Baja | Excelente para *streaming* (WebRTC de baja latencia), pero no es un grabador: la grabación hay que resolverla aparte igualmente. |
| **MediaMTX** (ex rtsp-simple-server) | 15–35 MB | Baja (Go, un solo binario) | Sí, ilimitadas fuentes | **Sí, nativa**: graba segmentos por tiempo, borra por edad, todo por config YAML | Baja | **Elegido.** Es exactamente el punto óptimo entre liviano y completo. |
| **ffmpeg** (solo) | 20–50 MB por proceso | Depende de códec | Sí, un proceso por cámara | Sí, pero hay que scriptear rotación y limpieza a mano | Media | Se usa **como puente** MJPEG→RTSP, no como grabador final (MediaMTX hace eso mejor y con menos scripts). |

## 3. Decisión final

**MediaMTX como núcleo del sistema**, con **ffmpeg** como adaptador de entrada
(porque el ESP32-CAM entrega MJPEG por HTTP, no RTSP), y un **panel web propio
en Node/Express** liviano (sin base de datos) para la parte de usuario.

Motivos:

- MediaMTX es un único binario Go sin dependencias, ~20-35 MB de RAM en reposo,
  y su grabación a disco es **nativa** (no hay que reinventar rotación de
  archivos con scripts frágiles): se configura `record: yes`,
  `recordSegmentDuration` y `recordDeleteAfter` por cada "path" (cámara).
- Soporta servir el mismo stream en RTSP, RTMP, HLS y WebRTC simultáneamente.
  Para el celular, **HLS** es lo más compatible (funciona en cualquier
  navegador móvil sin apps adicionales) y **WebRTC** da menor latencia si el
  navegador lo soporta.
- Al no requerir detección de movimiento por CPU (Motion/Frigate/ZoneMinder lo
  hacen frame a frame), el consumo de CPU se reduce a: 1 proceso ffmpeg de
  transcodificación liviana por cámara (usando el encoder de hardware
  `h264_v4l2m2m` de la Pi) + MediaMTX haciendo solo remux/grabación (sin
  recodificar de nuevo).
- Escalar a 2, 3, 4 cámaras es agregar una entrada más al YAML de MediaMTX y
  una instancia más del servicio `ffmpeg-camera@.service` (systemd template),
  sin tocar nada más.

### Por qué no Docker

Se evaluó Docker y **se descarta** para este caso puntual:

- El *overhead* de Docker en sí (contenedor + daemon `dockerd` + `containerd`)
  suele sumar 40-80 MB de RAM en reposo en ARM, más el costo de las imágenes
  base de cada contenedor (una imagen de Node completa, otra de MediaMTX, etc.)
  frente a instalar los binarios nativos directamente.
- En una Pi de 1 GB ese overhead es un porcentaje demasiado grande del total
  disponible (puede ser 8-10% de la RAM total solo por tener Docker corriendo,
  sin contar los contenedores).
- Ni MediaMTX ni Node.js necesitan aislamiento fuerte aquí (es un sistema de
  un solo usuario, en una red doméstica confiable), así que el beneficio de
  Docker (portabilidad, aislamiento) no compensa su costo en RAM.
- Alternativa si en el futuro se migra a una Pi con 2GB+ o 4GB: ahí sí Docker
  vale la pena por facilidad de mantenimiento/actualización, y este mismo
  stack (MediaMTX + ffmpeg + Node) se puede dockerizar sin cambios de fondo.

### Por qué no MJPEG "puro" sin transcodificar

Sería más liviano en CPU (sin encoder), pero MJPEG consume 3-6x más ancho de
banda y espacio en disco que H.264 para la misma calidad visual, y no es
compatible de forma nativa con reproductores HLS en el celular. El costo de
transcodificar con el encoder de hardware de la Pi 4 es bajo (unos pocos % de
CPU por cámara), así que vale la pena.

## 4. Sistema operativo

**Raspberry Pi OS Lite (64-bit, Bookworm)**. Motivos:

- Sin entorno gráfico (ahorra ~150-200 MB de RAM respecto a la versión Desktop).
- 64-bit aprovecha mejor el Cortex-A72 del Pi 4 y es el target recomendado
  actualmente por la Raspberry Pi Foundation.
- Soporte de primera mano para `v4l2` / `libcamera` y el encoder de hardware
  `h264_v4l2m2m`, necesario para que ffmpeg transcodifique sin saturar la CPU.
- Base Debian: `apt` con paquetes de MediaMTX/ffmpeg/Node.js maduros, y
  documentación abundante para systemd, fstab, ufw, etc.

## 5. Resolución y FPS recomendados por cámara

El ESP32-CAM (OV2640) soporte hasta UXGA (1600x1200), pero a mayor resolución
más partido el JPEG en Wi-Fi y más carga de transcodificación en la Pi.

| Resolución | Uso recomendado | Notas |
|---|---|---|
| 640x480 (VGA) | Cámaras secundarias / muchas cámaras | FPS estable 15-20, bajísimo consumo |
| **800x600 (SVGA)** | **Recomendado por defecto** | Buen balance nitidez/ancho de banda, 10-15 FPS estables por el OV2640 |
| 1024x768 (XGA) | Cámara principal, poca cantidad | 8-10 FPS, sube bastante el uso de CPU al transcodificar |
| 1600x1200 (UXGA) | Solo si necesitas detalle fino y 1 sola cámara | FPS bajan a 5-6, no recomendado para vigilancia continua |

**Elección por defecto: SVGA (800x600) a 10 FPS, calidad JPEG 10-12.** Es el
punto donde el OV2640 entrega imagen estable sin saturar el Wi-Fi 2.4GHz ni el
encoder de hardware de la Pi. Todo esto es configurable desde el firmware
(`config.h`) y también en caliente vía los endpoints HTTP del propio firmware.

## 6. Estimación de recursos (por cámara, en régimen estable)

| Recurso | Estimado por cámara | 4 cámaras |
|---|---|---|
| RAM (proceso ffmpeg) | ~25-35 MB | ~100-140 MB |
| RAM MediaMTX (compartida, no por cámara) | ~25-40 MB total | igual |
| CPU (con encoder hw v4l2m2m) | 5-10% de un núcleo | 20-40% total (Pi 4 tiene 4 núcleos) |
| Ancho de banda WiFi (SVGA/H.264/10fps) | ~0.5-1 Mbps | ~2-4 Mbps |
| Espacio en disco (H.264, 24/7) | ~2-4 GB/día | ~8-16 GB/día |
| Temperatura CPU esperada | 50-60°C con disipador pasivo | vigilar con `vcgencmd measure_temp` |

Con 1 GB de RAM total, el diseño anterior deja margen cómodo hasta **3-4
cámaras**. Más allá de eso, se recomienda subir a una Pi 4 de 2GB/4GB (el
software no cambia, solo la capacidad).
