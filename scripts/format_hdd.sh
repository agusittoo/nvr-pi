#!/usr/bin/env bash
# =============================================================================
# format_hdd.sh — Formatea el HDD USB y lo deja listo como almacenamiento
#                 principal de grabaciones.
#
# USO:
#   sudo ./format_hdd.sh /dev/sda
#
# ADVERTENCIA: esto BORRA TODO el contenido del disco indicado. Verificá con
# `lsblk` cuál es tu disco antes de correrlo.
# =============================================================================
set -euo pipefail

if [[ $EUID -ne 0 ]]; then
  echo "Este script debe correr como root (usa sudo)." >&2
  exit 1
fi

DEVICE="${1:-}"
if [[ -z "$DEVICE" ]]; then
  echo "Uso: sudo $0 /dev/sdX   (ej: /dev/sda)"
  echo
  echo "Discos detectados actualmente:"
  lsblk -o NAME,SIZE,TYPE,MOUNTPOINT
  exit 1
fi

if [[ ! -b "$DEVICE" ]]; then
  echo "ERROR: $DEVICE no es un dispositivo de bloque válido." >&2
  exit 1
fi

echo "=============================================="
echo " Vas a formatear COMPLETAMENTE: $DEVICE"
echo " Se perderá TODO el contenido actual."
echo "=============================================="
lsblk "$DEVICE"
read -rp "Escribí 'BORRAR' en mayúsculas para continuar: " confirm
if [[ "$confirm" != "BORRAR" ]]; then
  echo "Cancelado."
  exit 1
fi

echo "[1/5] Desmontando particiones existentes (si las hay)..."
umount "${DEVICE}"* 2>/dev/null || true

echo "[2/5] Creando nueva tabla de particiones GPT..."
parted -s "$DEVICE" mklabel gpt

echo "[3/5] Creando partición única con todo el espacio..."
parted -s "$DEVICE" mkpart primary ext4 0% 100%

# En discos SATA/USB, la partición 1 suele ser ${DEVICE}1 (ej: /dev/sda1)
PARTITION="${DEVICE}1"
sleep 2  # da tiempo al kernel a registrar la nueva partición

echo "[4/5] Formateando como ext4..."
# ext4 elegido por: soporte nativo excelente en Linux, journaling (más seguro
# ante cortes de luz que interrumpen grabaciones), y sin límite práctico de
# tamaño de archivo/partición para uso de video contínuo.
# -m 1 : reserva solo 1% para root (por defecto es 5%, desperdicia espacio
#        en discos grandes dedicados solo a video).
mkfs.ext4 -F -m 1 -L "NVR_VIDEOS" "$PARTITION"

echo "[5/5] Listo. Partición creada:"
lsblk "$DEVICE"

echo
echo "Siguiente paso: agregar la entrada a /etc/fstab para montaje automático."
echo "Obtené el UUID con:  sudo blkid $PARTITION"
echo "Y agregá en /etc/fstab una línea como:"
echo '  UUID=<uuid-aqui>  /videos  ext4  defaults,noatime,nofail  0  2'
echo
echo "(el script setup.sh hace esto automáticamente si le pasás el UUID)"
