#!/usr/bin/env bash
# =============================================================================
# add_camera.sh — Agrega una cámara nueva al sistema sin rehacer la instalación.
#
# USO:
#   sudo ./add_camera.sh camara3 192.168.1.53
#
#   camara3       -> nombre lógico de la cámara (sin espacios)
#   192.168.1.53  -> IP (o hostname .local) del ESP32-CAM en la red
# =============================================================================
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Correr como root (sudo)." >&2
  exit 1
fi

NOMBRE="${1:-}"
IP_CAMARA="${2:-}"

if [[ -z "$NOMBRE" || -z "$IP_CAMARA" ]]; then
  echo "Uso: sudo $0 <nombre_camara> <ip_o_host_esp32cam>"
  echo "Ejemplo: sudo $0 camara3 192.168.1.53"
  exit 1
fi

MEDIAMTX_CONF="/opt/mediamtx/mediamtx.yml"
ENV_DIR="/etc/nvr"
ENV_FILE="$ENV_DIR/${NOMBRE}.env"

echo "[1/4] Creando carpeta de grabaciones para $NOMBRE..."
mkdir -p "/videos/$NOMBRE"
chown -R nvr:nvr "/videos/$NOMBRE"
chmod -R 750 "/videos/$NOMBRE"

echo "[2/4] Agregando path en mediamtx.yml..."
if grep -q "^  ${NOMBRE}:" "$MEDIAMTX_CONF"; then
  echo "  -> Ya existe una entrada '$NOMBRE' en mediamtx.yml, no se duplica."
else
  # Insertamos el nuevo bloque justo antes de la línea "all_others:"
  awk -v cam="$NOMBRE" '
    /^  all_others:/ && !done {
      print "  " cam ":"
      print "    record: yes"
      print "    recordPath: /videos/" cam "/%Y-%m-%d/%H-%M-%S-%f"
      print "    recordFormat: fmp4"
      print "    recordSegmentDuration: 10m"
      print "    recordDeletAfter: 720h"
      print ""
      done=1
    }
    { print }
  ' "$MEDIAMTX_CONF" > "${MEDIAMTX_CONF}.tmp" && mv "${MEDIAMTX_CONF}.tmp" "$MEDIAMTX_CONF"
  echo "  -> Entrada agregada."
fi

echo "[3/4] Creando archivo de entorno para la instancia de ffmpeg..."
mkdir -p "$ENV_DIR"
cat > "$ENV_FILE" <<EOF
# Configuración de la instancia ffmpeg para $NOMBRE
CAMERA_NAME=$NOMBRE
CAMERA_SOURCE_URL=http://$IP_CAMARA/stream
RTSP_TARGET=rtsp://127.0.0.1:8554/$NOMBRE
EOF
echo "  -> $ENV_FILE creado."

echo "[4/4] Habilitando e iniciando el servicio systemd para $NOMBRE..."
systemctl enable --now "ffmpeg-camera@${NOMBRE}.service"
systemctl restart mediamtx.service

echo
echo "Listo. $NOMBRE agregada."
echo "  - Fuente ESP32-CAM: http://$IP_CAMARA/stream"
echo "  - RTSP interno:     rtsp://127.0.0.1:8554/$NOMBRE"
echo "  - Grabaciones en:   /videos/$NOMBRE/"
echo
echo "Verificar con:"
echo "  systemctl status ffmpeg-camera@${NOMBRE}.service"
echo "  journalctl -u ffmpeg-camera@${NOMBRE}.service -f"
echo
echo "No olvides agregar '$NOMBRE' también en webapp/.env (CAMERAS=...) y reiniciar nvr-web.service."
