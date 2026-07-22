/**
 * =============================================================================
 * server.js — Panel web del NVR (Node.js + Express)
 * =============================================================================
 * Responsabilidades de este servidor (deliberadamente NO maneja video en sí,
 * eso lo hace MediaMTX):
 *   - Servir la interfaz estática (public/)
 *   - Listar grabaciones por cámara/fecha
 *   - Descargar y borrar grabaciones puntuales
 *   - Informar espacio libre/usado del HDD
 *   - Informar estado de cada cámara (consultando la API interna de MediaMTX)
 *   - Proteger todo con usuario/clave (HTTP Basic Auth)
 * =============================================================================
 */

require('dotenv').config();
const express = require('express');
const basicAuth = require('express-basic-auth');
const fs = require('fs');
const path = require('path');
const os = require('os');
const { execSync } = require('child_process');

const app = express();

const PORT = process.env.PORT || 8080;
const VIDEOS_DIR = process.env.VIDEOS_DIR || '/videos';
const CAMERAS = (process.env.CAMERAS || 'camara1,camara2')
  .split(',')
  .map((c) => c.trim())
  .filter(Boolean);
const MEDIAMTX_HLS_BASE = process.env.MEDIAMTX_HLS_BASE || 'http://localhost:8888';
const MEDIAMTX_API_BASE = process.env.MEDIAMTX_API_BASE || 'http://127.0.0.1:9997';

// -----------------------------------------------------------------------------
// Autenticación básica para TODO el panel (incluida la API)
// -----------------------------------------------------------------------------
app.use(
  basicAuth({
    users: { [process.env.WEB_USER || 'admin']: process.env.WEB_PASSWORD || 'change_me' },
    challenge: true,
    realm: 'NVR Casero',
  })
);

app.use(express.json());
app.use(express.static(path.join(__dirname, 'public')));

// -----------------------------------------------------------------------------
// Utilidad: sanitiza nombres para evitar path traversal (../../etc)
// -----------------------------------------------------------------------------
function isSafeSegment(segment) {
  return typeof segment === 'string' && /^[a-zA-Z0-9_\-.:]+$/.test(segment) && !segment.includes('..');
}

// -----------------------------------------------------------------------------
// GET /api/cameras — lista de cámaras configuradas + su estado en MediaMTX
// -----------------------------------------------------------------------------
app.get('/api/cameras', async (req, res) => {
  let mediamtxPaths = {};
  try {
    const response = await fetch(`${MEDIAMTX_API_BASE}/v3/paths/list`);
    if (response.ok) {
      const data = await response.json();
      for (const item of data.items || []) {
        mediamtxPaths[item.name] = item;
      }
    }
  } catch (err) {
    console.error('No se pudo consultar la API de MediaMTX:', err.message);
  }

  const cameras = CAMERAS.map((name) => {
    const info = mediamtxPaths[name];
    return {
      name,
      online: !!(info && info.ready),
      bytesReceived: info ? info.bytesReceived : null,
      hlsUrl: `${MEDIAMTX_HLS_BASE}/${name}/index.m3u8`,
      whepUrl: `${MEDIAMTX_HLS_BASE.replace(':8888', ':8889')}/${name}/whep`,
    };
  });

  res.json({ cameras });
});

// -----------------------------------------------------------------------------
// GET /api/storage — espacio usado/libre del HDD de grabaciones
// -----------------------------------------------------------------------------
app.get('/api/storage', (req, res) => {
  try {
    const output = execSync(`df -B1 --output=size,used,avail,pcent ${VIDEOS_DIR}`).toString();
    const lines = output.trim().split('\n');
    const [size, used, avail, pcent] = lines[1].trim().split(/\s+/);
    res.json({
      totalBytes: Number(size),
      usedBytes: Number(used),
      availableBytes: Number(avail),
      usedPercent: pcent,
    });
  } catch (err) {
    res.status(500).json({ error: 'No se pudo leer el uso de disco', detail: err.message });
  }
});

// -----------------------------------------------------------------------------
// GET /api/recordings/:camera — lista de fechas disponibles para una cámara
// -----------------------------------------------------------------------------
app.get('/api/recordings/:camera', (req, res) => {
  const { camera } = req.params;
  if (!isSafeSegment(camera) || !CAMERAS.includes(camera)) {
    return res.status(400).json({ error: 'Cámara inválida' });
  }
  const camDir = path.join(VIDEOS_DIR, camera);
  if (!fs.existsSync(camDir)) return res.json({ dates: [] });

  const dates = fs
    .readdirSync(camDir, { withFileTypes: true })
    .filter((d) => d.isDirectory())
    .map((d) => d.name)
    .sort()
    .reverse();

  res.json({ dates });
});

// -----------------------------------------------------------------------------
// GET /api/recordings/:camera/:date — archivos grabados ese día
// -----------------------------------------------------------------------------
app.get('/api/recordings/:camera/:date', (req, res) => {
  const { camera, date } = req.params;
  if (!isSafeSegment(camera) || !isSafeSegment(date) || !CAMERAS.includes(camera)) {
    return res.status(400).json({ error: 'Parámetros inválidos' });
  }
  const dayDir = path.join(VIDEOS_DIR, camera, date);
  if (!fs.existsSync(dayDir)) return res.json({ files: [] });

  const files = fs
    .readdirSync(dayDir)
    .filter((f) => f.endsWith('.mp4'))
    .map((f) => {
      const stat = fs.statSync(path.join(dayDir, f));
      return { name: f, sizeBytes: stat.size, modifiedAt: stat.mtime };
    })
    .sort((a, b) => a.name.localeCompare(b.name));

  res.json({ files });
});

// -----------------------------------------------------------------------------
// GET /api/download/:camera/:date/:file — descarga directa
// -----------------------------------------------------------------------------
app.get('/api/download/:camera/:date/:file', (req, res) => {
  const { camera, date, file } = req.params;
  if (
    !isSafeSegment(camera) ||
    !isSafeSegment(date) ||
    !isSafeSegment(file) ||
    !CAMERAS.includes(camera) ||
    !file.endsWith('.mp4')
  ) {
    return res.status(400).send('Parámetros inválidos');
  }
  const filePath = path.join(VIDEOS_DIR, camera, date, file);
  if (!fs.existsSync(filePath)) return res.status(404).send('Archivo no encontrado');
  res.download(filePath);
});

// -----------------------------------------------------------------------------
// DELETE /api/recordings/:camera/:date/:file — borrado manual de una grabación
// -----------------------------------------------------------------------------
app.delete('/api/recordings/:camera/:date/:file', (req, res) => {
  const { camera, date, file } = req.params;
  if (
    !isSafeSegment(camera) ||
    !isSafeSegment(date) ||
    !isSafeSegment(file) ||
    !CAMERAS.includes(camera) ||
    !file.endsWith('.mp4')
  ) {
    return res.status(400).json({ error: 'Parámetros inválidos' });
  }
  const filePath = path.join(VIDEOS_DIR, camera, date, file);
  if (!fs.existsSync(filePath)) return res.status(404).json({ error: 'No encontrado' });

  fs.unlinkSync(filePath);

  // Si la carpeta del día quedó vacía, la eliminamos también
  const dayDir = path.join(VIDEOS_DIR, camera, date);
  if (fs.readdirSync(dayDir).length === 0) fs.rmdirSync(dayDir);

  res.json({ ok: true });
});

// -----------------------------------------------------------------------------
// GET /api/system — info general del sistema (uptime, hostname, hora)
// -----------------------------------------------------------------------------
app.get('/api/system', (req, res) => {
  res.json({
    hostname: os.hostname(),
    uptimeSeconds: os.uptime(),
    loadAvg: os.loadavg(),
    now: new Date().toISOString(),
  });
});

app.listen(PORT, () => {
  console.log(`[nvr-web] escuchando en http://0.0.0.0:${PORT}`);
  console.log(`[nvr-web] cámaras configuradas: ${CAMERAS.join(', ')}`);
});
