# NVR Casero — Raspberry Pi 4 (1GB) + ESP32-CAM

Sistema de videovigilancia local, sin nube, diseñado específicamente para correr
cómodo en una Raspberry Pi 4 de **1 GB de RAM**.

Este repositorio contiene **todo** lo necesario: firmware ESP32-CAM, scripts de
instalación, servicios systemd, configuración del servidor de streaming/grabación,
y una interfaz web (Node/Express) para ver cámaras en vivo, navegar grabaciones,
borrarlas y monitorear el estado del sistema desde el celular.

```
nvr-project/
├── README.md                      ← estás aquí
├── docs/
│   ├── ARCHITECTURE.md            ← análisis comparativo y decisión técnica
│   ├── INSTALL.md                 ← guía paso a paso, copiar y pegar
│   ├── SECURITY.md                ← hardening, HTTPS, firewall
│   └── TROUBLESHOOTING.md         ← errores comunes y soluciones
├── firmware/esp32cam/
│   ├── esp32cam.ino               ← firmware completo, comentado
│   └── config.h                   ← credenciales / parámetros (NO subir a git público)
├── mediamtx/
│   └── mediamtx.yml               ← config del servidor de streaming + grabación
├── scripts/
│   ├── setup.sh                   ← instalador maestro (idempotente)
│   ├── format_hdd.sh               ← formatea y prepara el HDD
│   ├── create_folders.sh          ← estructura /videos
│   ├── cleanup_old_recordings.sh  ← borra grabaciones viejas si el disco > 90%
│   ├── add_camera.sh              ← agrega una cámara nueva (escalabilidad)
│   └── health_check.sh            ← chequeo de salud del sistema
├── systemd/
│   ├── mediamtx.service
│   ├── ffmpeg-camera@.service     ← plantilla, una instancia por cámara
│   └── nvr-cleanup.service / .timer
└── webapp/                        ← interfaz web (Node + Express)
    ├── package.json
    ├── server.js
    ├── .env.example
    └── public/
        ├── index.html
        ├── style.css
        └── app.js
```

## Resumen de la arquitectura elegida

```
ESP32-CAM (MJPEG por HTTP)
        │  WiFi
        ▼
Raspberry Pi 4
 ┌─────────────────────────────────────────────┐
 │ ffmpeg (1 proceso liviano por cámara)        │
 │   MJPEG → H.264 (encoder hw v4l2m2m) → RTSP  │
 │                     │                        │
 │                     ▼                        │
 │              MediaMTX (Go, ~25 MB RAM)        │
 │   - recibe RTSP de ffmpeg                     │
 │   - graba segmentos .mp4 en el HDD            │
 │   - sirve HLS / WebRTC / RTSP a los clientes   │
 │                     │                        │
 │                     ▼                        │
 │           Node.js + Express (panel web)       │
 │   - embebe el player HLS/WebRTC de MediaMTX    │
 │   - lista/descarga/borra grabaciones           │
 │   - muestra espacio en disco y estado de cámaras│
 └─────────────────────────────────────────────┘
        │
        ▼
   HDD por USB (/videos/camaraN/YYYY-MM-DD/*.mp4)
```

Ver el detalle completo, comparación de alternativas y justificación en
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Orden de instalación recomendado

1. Leer `docs/ARCHITECTURE.md` (por qué esta arquitectura).
2. Seguir `docs/INSTALL.md` de punta a punta.
3. Aplicar `docs/SECURITY.md`.
4. Si algo falla, revisar `docs/TROUBLESHOOTING.md`.

Todo el código está comentado y pensado para copiar/pegar directamente en la Pi.
