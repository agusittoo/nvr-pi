#!/usr/bin/env bash
# =============================================================================
# setup.sh — Instalador maestro del sistema NVR sobre Raspberry Pi OS Lite.
#
# Es idempotente: se puede correr varias veces sin romper nada ya instalado.
#
# USO recomendado (ver docs/INSTALL.md para el detalle paso a paso):
#   sudo ./setup.sh
#
# Antes de correr esto:
#   1. El HDD ya debe estar formateado (scripts/format_hdd.sh) y montado.
#   2. Debés conocer el UUID de la partición del HDD (blkid).
# =============================================================================
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Correr como root (sudo ./setup.sh)" >&2
  exit 1
fi

PROJECT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MEDIAMTX_VERSION="v1.9.3"   # ajustar a la última versión estable al instalar
NVR_USER="nvr"
NVR_GROUP="nvr"

echo "== [1/9] Creando usuario de servicio '$NVR_USER' =="
if ! id "$NVR_USER" &>/dev/null; then
  useradd -r -s /usr/sbin/nologin -d /opt/nvr "$NVR_USER"
  echo "  Usuario creado."
else
  echo "  Usuario ya existe, se omite."
fi
# Necesita pertenecer a 'video' para usar el encoder de hardware v4l2m2m
usermod -aG video "$NVR_USER"

echo "== [2/9] Actualizando el sistema e instalando dependencias =="
apt update
apt full-upgrade -y
apt install -y ffmpeg curl wget tar python3 unattended-upgrades ufw \
               v4l-utils git nodejs npm

echo "== [3/9] Verificando encoder de hardware H.264 (v4l2m2m) =="
if ffmpeg -encoders 2>/dev/null | grep -q h264_v4l2m2m; then
  echo "  OK: h264_v4l2m2m disponible."
else
  echo "  ADVERTENCIA: no se detectó h264_v4l2m2m. Revisar /boot/firmware/config.txt"
  echo "  (debe tener 'dtoverlay=vc4-kms-v3d' y estar en Raspberry Pi OS actualizado)."
fi

echo "== [4/9] Instalando MediaMTX =="
if [[ ! -x /opt/mediamtx/mediamtx ]]; then
  mkdir -p /opt/mediamtx
  ARCH=$(uname -m)
  case "$ARCH" in
    aarch64) MTX_ARCH="linux_arm64v8" ;;
    armv7l)  MTX_ARCH="linux_armv7" ;;
    *) echo "Arquitectura no soportada automáticamente: $ARCH"; exit 1 ;;
  esac
  TMPFILE=$(mktemp)
  wget -q "https://github.com/bluenviron/mediamtx/releases/download/${MEDIAMTX_VERSION}/mediamtx_${MEDIAMTX_VERSION}_${MTX_ARCH}.tar.gz" -O "$TMPFILE"
  tar -xzf "$TMPFILE" -C /opt/mediamtx
  rm -f "$TMPFILE"
  echo "  MediaMTX instalado en /opt/mediamtx"
else
  echo "  MediaMTX ya instalado, se omite descarga."
fi
cp -f "$PROJECT_DIR/mediamtx/mediamtx.yml" /opt/mediamtx/mediamtx.yml
chown -R "$NVR_USER":"$NVR_GROUP" /opt/mediamtx

echo "== [5/9] Creando estructura de /videos =="
bash "$PROJECT_DIR/scripts/create_folders.sh" camara1 camara2

echo "== [6/9] Instalando servicios systemd =="
cp -f "$PROJECT_DIR/systemd/mediamtx.service" /etc/systemd/system/
cp -f "$PROJECT_DIR/systemd/ffmpeg-camera@.service" /etc/systemd/system/
cp -f "$PROJECT_DIR/systemd/nvr-cleanup.service" /etc/systemd/system/
cp -f "$PROJECT_DIR/systemd/nvr-cleanup.timer" /etc/systemd/system/
cp -f "$PROJECT_DIR/systemd/nvr-web.service" /etc/systemd/system/
cp -f "$PROJECT_DIR/scripts/cleanup_old_recordings.sh" /opt/mediamtx/cleanup_old_recordings.sh
chmod +x /opt/mediamtx/cleanup_old_recordings.sh

mkdir -p /etc/nvr
if [[ ! -f /etc/nvr/camara1.env ]]; then
  cat > /etc/nvr/camara1.env <<'EOF'
CAMERA_NAME=camara1
CAMERA_SOURCE_URL=http://camara1.local/stream
RTSP_TARGET=rtsp://127.0.0.1:8554/camara1
EOF
fi
if [[ ! -f /etc/nvr/camara2.env ]]; then
  cat > /etc/nvr/camara2.env <<'EOF'
CAMERA_NAME=camara2
CAMERA_SOURCE_URL=http://camara2.local/stream
RTSP_TARGET=rtsp://127.0.0.1:8554/camara2
EOF
fi
echo "  Editá /etc/nvr/camara1.env y camara2.env con la IP real de cada ESP32-CAM."

echo "== [7/9] Instalando la aplicación web (Node/Express) =="
mkdir -p /opt/nvr-web
cp -rf "$PROJECT_DIR/webapp/"* /opt/nvr-web/
if [[ ! -f /opt/nvr-web/.env ]]; then
  cp /opt/nvr-web/.env.example /opt/nvr-web/.env
  echo "  Creado /opt/nvr-web/.env a partir del ejemplo. IMPORTANTE: editar usuario/clave."
fi
(cd /opt/nvr-web && npm install --omit=dev)
chown -R "$NVR_USER":"$NVR_GROUP" /opt/nvr-web

echo "== [8/9] Habilitando e iniciando servicios =="
systemctl daemon-reload
systemctl enable --now mediamtx.service
systemctl enable --now ffmpeg-camera@camara1.service
systemctl enable --now ffmpeg-camera@camara2.service
systemctl enable --now nvr-cleanup.timer
systemctl enable --now nvr-web.service

echo "== [9/9] Firewall básico (ufw) =="
ufw allow OpenSSH
ufw allow 8080/tcp   comment 'Panel web NVR'
ufw allow 8888/tcp   comment 'MediaMTX HLS'
ufw allow 8889/tcp   comment 'MediaMTX WebRTC'
ufw --force enable

echo
echo "================================================================"
echo " Instalación base completa."
echo " Revisá docs/SECURITY.md para terminar el endurecimiento (HTTPS,"
echo " contraseñas, bloqueo de accesos externos)."
echo
echo " Panel web:  http://<ip-de-la-pi>:8080"
echo "================================================================"
