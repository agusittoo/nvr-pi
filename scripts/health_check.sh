#!/usr/bin/env bash
# =============================================================================
# health_check.sh — Diagnóstico rápido del sistema NVR completo.
# Útil para correr manualmente o incluir en el panel web / cron de alertas.
#
# USO:
#   ./health_check.sh
# =============================================================================
set -uo pipefail

echo "================ NVR Health Check ================"
date

echo
echo "--- CPU / Temperatura ---"
if command -v vcgencmd &>/dev/null; then
  vcgencmd measure_temp
  vcgencmd measure_clock arm
else
  echo "vcgencmd no disponible (¿no es una Raspberry Pi?)"
fi
uptime

echo
echo "--- Memoria ---"
free -h

echo
echo "--- Disco (/videos) ---"
df -h /videos 2>/dev/null || echo "ADVERTENCIA: /videos no está montado."

echo
echo "--- Servicios ---"
for svc in mediamtx.service nvr-web.service nvr-cleanup.timer; do
  estado=$(systemctl is-active "$svc" 2>/dev/null)
  echo "  $svc: $estado"
done

echo
echo "--- Instancias de cámaras (ffmpeg-camera@) ---"
systemctl list-units 'ffmpeg-camera@*' --no-legend 2>/dev/null | while read -r line; do
  echo "  $line"
done

echo
echo "--- Estado de cámaras (vía API de MediaMTX) ---"
if command -v curl &>/dev/null; then
  curl -s http://127.0.0.1:9997/v3/paths/list | python3 -m json.tool 2>/dev/null \
    || echo "No se pudo consultar la API de MediaMTX (¿está corriendo?)"
else
  echo "curl no instalado"
fi

echo
echo "===================================================="
