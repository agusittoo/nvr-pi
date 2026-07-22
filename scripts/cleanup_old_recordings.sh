#!/usr/bin/env bash
# =============================================================================
# cleanup_old_recordings.sh — Borra las grabaciones más antiguas cuando el
#                              disco supera un % de uso configurable.
#
# Se ejecuta periódicamente vía systemd timer (ver systemd/nvr-cleanup.timer),
# por defecto cada 15 minutos.
#
# Lógica:
#   1. Mide el % de uso de /videos.
#   2. Si supera UMBRAL_PORCENTAJE, borra el archivo .mp4 más antiguo de TODO
#      /videos (recursivo, todas las cámaras), y vuelve a medir.
#   3. Repite hasta bajar del umbral o hasta un máximo de iteraciones de
#      seguridad (para no borrar todo en un bucle infinito si algo anda mal).
#   4. Además, borra carpetas de fecha que queden vacías tras el borrado.
#
# Todo queda registrado en el journal (journalctl -u nvr-cleanup.service).
# =============================================================================
set -euo pipefail

VIDEOS_DIR="/videos"
UMBRAL_PORCENTAJE=90       # a partir de acá empieza a borrar
MAX_ITERACIONES=500        # límite de seguridad por corrida
MIN_ARCHIVOS_A_CONSERVAR=1 # nunca borra si solo queda 1 archivo grabado

log() {
  echo "[$(date '+%Y-%m-%d %H:%M:%S')] $*"
}

uso_actual() {
  df --output=pcent "$VIDEOS_DIR" | tail -1 | tr -dc '0-9'
}

if [[ ! -d "$VIDEOS_DIR" ]]; then
  log "ERROR: $VIDEOS_DIR no existe o el HDD no está montado. Abortando."
  exit 1
fi

uso=$(uso_actual)
log "Uso actual de $VIDEOS_DIR: ${uso}%"

if (( uso < UMBRAL_PORCENTAJE )); then
  log "Por debajo del umbral (${UMBRAL_PORCENTAJE}%). No se borra nada."
  exit 0
fi

log "Uso >= ${UMBRAL_PORCENTAJE}%. Iniciando limpieza por antigüedad..."

iteracion=0
while (( uso >= UMBRAL_PORCENTAJE )) && (( iteracion < MAX_ITERACIONES )); do
  total_archivos=$(find "$VIDEOS_DIR" -type f -name "*.mp4" | wc -l)

  if (( total_archivos <= MIN_ARCHIVOS_A_CONSERVAR )); then
    log "Solo quedan $total_archivos archivo(s). Deteniendo por seguridad."
    break
  fi

  # Busca el archivo .mp4 más antiguo (por fecha de modificación) en TODAS
  # las cámaras, para repartir el borrado de forma justa entre ellas.
  archivo_mas_viejo=$(find "$VIDEOS_DIR" -type f -name "*.mp4" -printf '%T@ %p\n' 2>/dev/null \
    | sort -n | head -1 | cut -d' ' -f2-)

  if [[ -z "$archivo_mas_viejo" ]]; then
    log "No se encontraron más archivos .mp4 para borrar."
    break
  fi

  tam=$(du -h "$archivo_mas_viejo" 2>/dev/null | cut -f1)
  log "Borrando: $archivo_mas_viejo ($tam)"
  rm -f "$archivo_mas_viejo"

  ((iteracion++))
  uso=$(uso_actual)
done

# Limpieza de carpetas de fecha vacías (ej: /videos/camara1/2026-06-01/)
find "$VIDEOS_DIR" -mindepth 2 -maxdepth 2 -type d -empty -delete 2>/dev/null || true

log "Limpieza finalizada. Uso final: $(uso_actual)%. Iteraciones: $iteracion"
