#!/usr/bin/env bash
# =============================================================================
# create_folders.sh — Crea la estructura de carpetas de /videos y aplica
#                      permisos correctos para que MediaMTX (usuario 'nvr')
#                      y el panel web puedan escribir/leer.
#
# Estructura resultante:
#   /videos/
#     camara1/
#       2026-07-22/
#       2026-07-23/
#     camara2/
#       ...
#
# USO:
#   sudo ./create_folders.sh camara1 camara2 camara3
# =============================================================================
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Correr como root (sudo)." >&2
  exit 1
fi

BASE="/videos"
CAMERAS=("$@")

if [[ ${#CAMERAS[@]} -eq 0 ]]; then
  CAMERAS=("camara1" "camara2")
  echo "No se especificaron cámaras, usando por defecto: ${CAMERAS[*]}"
fi

# Usuario/grupo dedicado del sistema NVR (creado por setup.sh). Todos los
# servicios (mediamtx, ffmpeg, panel web) corren bajo este usuario, nunca
# como root, y así los archivos quedan con permisos consistentes.
NVR_USER="nvr"
NVR_GROUP="nvr"

mkdir -p "$BASE"

for cam in "${CAMERAS[@]}"; do
  mkdir -p "$BASE/$cam"
  echo "Creada: $BASE/$cam"
done

# El día de hoy y mañana, para que arranque grabando sin depender de un cron
# que aún no corrió
mkdir -p "$BASE"/*/"$(date +%F)"
mkdir -p "$BASE"/*/"$(date -d tomorrow +%F 2>/dev/null || date -v+1d +%F)"

chown -R "$NVR_USER":"$NVR_GROUP" "$BASE"
chmod -R 750 "$BASE"

echo
echo "Estructura final:"
find "$BASE" -maxdepth 2 -print
echo
echo "Permisos aplicados a usuario/grupo: $NVR_USER:$NVR_GROUP"
