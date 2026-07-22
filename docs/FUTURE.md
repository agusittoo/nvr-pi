# Mejoras futuras

Ideas para evolucionar el sistema sin rehacer lo ya construido:

- **Detección de movimiento liviana**: agregar un script Python con OpenCV
  que analice 1 de cada N frames del HLS (no el stream completo) y dispare
  una notificación (ej: ntfy.sh, ver abajo) solo con movimiento relevante,
  sin necesidad de migrar a Frigate.
- **Notificaciones push**: integrar `ntfy` (self-hosted, liviano) para avisar
  al celular cuando una cámara se desconecta, o cuando el disco supera 90%
  antes de que actúe la limpieza automática.
- **Autenticación por cámara individual**: hoy el panel usa un único
  usuario/clave; se podría agregar roles (solo-ver vs administrador) con JWT
  si el número de usuarios crece.
- **HTTPS con certificado válido sin Tailscale**: si en el futuro se expone
  el panel fuera de la red local, usar Let's Encrypt con DNS challenge (no
  requiere abrir el puerto 80/443).
- **Migrar a Docker**: si se pasa a una Pi de 2GB/4GB+, todo este stack
  (MediaMTX + ffmpeg + Node) se puede empaquetar en `docker-compose.yml` para
  facilitar backups/actualizaciones, sin cambiar la arquitectura.
- **Grabación con detección de eventos (pre/post-roll)**: en vez de grabar
  24/7, grabar continuamente en buffer circular corto + guardar
  permanentemente solo alrededor de eventos de movimiento, para ahorrar disco.
- **Más cámaras / cámaras exteriores con IR**: el firmware y `add_camera.sh`
  ya están pensados para escalar; para exteriores, considerar una carcasa
  IP65 para el ESP32-CAM y una fuente de alimentación PoE-to-USB si hay que
  correr cable largo.
- **Panel con autenticación por sesión en vez de Basic Auth**: mejora la UX
  en el celular (hoy el navegador reautentica en cada recarga fuerte); se
  puede migrar a cookies de sesión con `express-session` sin tocar el resto.
