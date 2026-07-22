# Seguridad

## 1. Usuario y contraseña

- **Panel web**: definidos en `/opt/nvr-web/.env` (`WEB_USER`, `WEB_PASSWORD`).
  Usar una clave fuerte, no la de ejemplo. Cambiar y reiniciar:
  ```bash
  sudo systemctl restart nvr-web.service
  ```
- **ESP32-CAM**: definidos en `firmware/esp32cam/config.h`
  (`STREAM_USER`, `STREAM_PASSWORD`). Distinta a la del panel web.
- **SSH de la Pi**: preferir autenticación por clave pública en vez de
  contraseña. Generar par de claves en tu PC (`ssh-keygen`) y copiar la
  pública con `ssh-copy-id pi@nvr-pi.local`. Luego, en la Pi:
  ```bash
  sudo nano /etc/ssh/sshd_config
  # PasswordAuthentication no
  sudo systemctl restart ssh
  ```

## 2. Firewall (ufw)

`setup.sh` ya deja habilitado ufw con reglas mínimas. Verificar:
```bash
sudo ufw status verbose
```
Deberían estar permitidos solo: SSH, 8080 (panel web), 8888 (HLS), 8889 (WebRTC).
Todo lo demás, denegado por defecto.

Si vas a acceder **solo desde la red local** (recomendado), no hace falta
abrir nada en el router. **No** se recomienda exponer estos puertos
directamente a Internet vía port-forwarding; para acceso remoto ver la
sección 5.

## 3. HTTPS

Dentro de la red local, HTTPS es opcional pero recomendable si el celular se
conecta a WiFis públicas ocasionalmente (para no viajar la clave del panel en
texto plano). Opciones:

- **Certificado autofirmado** (más simple, el navegador va a advertir la
  primera vez, aceptarlo una vez):
  ```bash
  cd /opt/nvr-web
  openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 \
    -subj "/CN=nvr-pi.local"
  ```
  Y modificar `server.js` para usar `https.createServer` con esos archivos
  (dejamos el server en HTTP plano por simplicidad de instalación; migrar a
  HTTPS es un cambio de unas pocas líneas si se necesita).
- **Alternativa recomendada si se quiere HTTPS "de verdad" sin advertencias**:
  usar Tailscale (ver sección 5), que da HTTPS válido automáticamente vía
  MagicDNS + Tailscale Serve, sin exponer nada a Internet.

## 4. Bloqueo de accesos externos

- No hacer port-forwarding de los puertos del NVR en el router.
- `ufw` deniega todo por defecto salvo lo explícitamente permitido.
- MediaMTX escucha su API de administración (`9997`) solo debería ser
  alcanzable desde `127.0.0.1` en la práctica (el panel web la consume
  localmente); no está en la lista de puertos abiertos en ufw, así que
  aunque el proceso escuche en todas las interfaces, el firewall igual la
  bloquea desde afuera de la Pi.

## 5. Acceso remoto seguro (opcional)

Si querés ver las cámaras estando fuera de casa **sin** abrir puertos en el
router, la opción más simple y segura es una VPN de malla como **Tailscale**
o **WireGuard**:

```bash
curl -fsSL https://tailscale.com/install.sh | sh
sudo tailscale up
```

Con esto, tu celular (con la app de Tailscale instalada y en la misma
"tailnet") puede acceder a `http://nvr-pi:8080` como si estuviera en la red
local, esté donde esté, sin exponer nada públicamente.

## 6. Actualizaciones

`setup.sh` instala `unattended-upgrades` para parches de seguridad
automáticos del sistema base. Revisar periódicamente:
```bash
sudo apt list --upgradable
```
Para MediaMTX y Node.js, al ser binarios/paquetes fuera del ciclo de apt,
conviene revisar cada 2-3 meses si hay versión nueva y repetir el paso
correspondiente de `setup.sh` manualmente.

## 7. Mínimo privilegio

Todos los servicios (MediaMTX, ffmpeg, panel web) corren bajo el usuario de
sistema `nvr` (sin login, sin shell), no como `root`, con
`NoNewPrivileges=true` y accesos de escritura restringidos solo a `/videos` y
sus propios directorios de trabajo (ver los `.service` en `systemd/`).
