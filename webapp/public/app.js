/**
 * app.js — Lógica del panel web del NVR.
 * Sin frameworks: DOM + fetch directos, para mantenerlo liviano en el celular.
 */

const cameraGrid = document.getElementById('cameraGrid');
const camSelect = document.getElementById('camSelect');
const dateSelect = document.getElementById('dateSelect');
const recordingsList = document.getElementById('recordingsList');
const cameraTileTpl = document.getElementById('camera-tile-template');
const recordingRowTpl = document.getElementById('recording-row-template');

// ---------------------------------------------------------------------------
// Reloj de la topbar
// ---------------------------------------------------------------------------
function tickClock() {
  document.getElementById('clock').textContent = new Date().toLocaleTimeString('es-CL');
}
setInterval(tickClock, 1000);
tickClock();

fetch('/api/system')
  .then((r) => r.json())
  .then((d) => (document.getElementById('hostname').textContent = d.hostname))
  .catch(() => {});

// ---------------------------------------------------------------------------
// Almacenamiento
// ---------------------------------------------------------------------------
function formatBytes(bytes) {
  if (!bytes && bytes !== 0) return '—';
  const units = ['B', 'KB', 'MB', 'GB', 'TB'];
  let i = 0;
  let val = bytes;
  while (val >= 1024 && i < units.length - 1) {
    val /= 1024;
    i++;
  }
  return `${val.toFixed(1)} ${units[i]}`;
}

function loadStorage() {
  fetch('/api/storage')
    .then((r) => r.json())
    .then((d) => {
      const pct = parseInt(d.usedPercent, 10) || 0;
      document.getElementById('storageBar').style.width = `${pct}%`;
      document.getElementById('storagePercent').textContent = `${pct}%`;
      document.getElementById('storageUsed').textContent = `${formatBytes(d.usedBytes)} usado`;
      document.getElementById('storageFree').textContent = `${formatBytes(d.availableBytes)} libre`;
    })
    .catch(() => {
      document.getElementById('storagePercent').textContent = 'error';
    });
}

// ---------------------------------------------------------------------------
// Cámaras en vivo (HLS vía hls.js, con fallback nativo para Safari/iOS)
// ---------------------------------------------------------------------------
function loadCameras() {
  fetch('/api/cameras')
    .then((r) => r.json())
    .then((d) => {
      cameraGrid.innerHTML = '';
      camSelect.innerHTML = '';

      d.cameras.forEach((cam) => {
        // Tarjeta de video
        const tile = cameraTileTpl.content.cloneNode(true);
        tile.querySelector('.camera-name').textContent = cam.name;
        const statusEl = tile.querySelector('.camera-status');
        const dotEl = tile.querySelector('.rec-dot');
        statusEl.textContent = cam.online ? 'en línea' : 'sin señal';
        statusEl.classList.add(cam.online ? 'online' : 'offline');
        if (cam.online) dotEl.classList.add('live');

        const videoEl = tile.querySelector('.camera-video');
        if (cam.online) attachHls(videoEl, cam.hlsUrl);

        cameraGrid.appendChild(tile);

        // Opción en el selector de grabaciones
        const opt = document.createElement('option');
        opt.value = cam.name;
        opt.textContent = cam.name;
        camSelect.appendChild(opt);
      });

      if (d.cameras.length) loadDates(camSelect.value);
    })
    .catch((err) => {
      cameraGrid.innerHTML = `<p class="empty-state">No se pudo conectar con el servidor de cámaras.</p>`;
    });
}

function attachHls(videoEl, url) {
  if (window.Hls && Hls.isSupported()) {
    const hls = new Hls({ maxBufferLength: 4, liveSyncDuration: 2 });
    hls.loadSource(url);
    hls.attachMedia(videoEl);
    hls.on(Hls.Events.MANIFEST_PARSED, () => videoEl.play().catch(() => {}));
  } else if (videoEl.canPlayType('application/vnd.apple.mpegurl')) {
    videoEl.src = url;
    videoEl.addEventListener('loadedmetadata', () => videoEl.play().catch(() => {}));
  }
}

// ---------------------------------------------------------------------------
// Grabaciones: fechas y archivos
// ---------------------------------------------------------------------------
function loadDates(camera) {
  if (!camera) return;
  fetch(`/api/recordings/${encodeURIComponent(camera)}`)
    .then((r) => r.json())
    .then((d) => {
      dateSelect.innerHTML = '';
      d.dates.forEach((date) => {
        const opt = document.createElement('option');
        opt.value = date;
        opt.textContent = date;
        dateSelect.appendChild(opt);
      });
      if (d.dates.length) loadFiles(camera, dateSelect.value);
      else {
        recordingsList.innerHTML = '<p class="empty-state">Sin grabaciones para esta cámara todavía.</p>';
      }
    });
}

function loadFiles(camera, date) {
  if (!camera || !date) return;
  fetch(`/api/recordings/${encodeURIComponent(camera)}/${encodeURIComponent(date)}`)
    .then((r) => r.json())
    .then((d) => {
      recordingsList.innerHTML = '';
      if (!d.files.length) {
        recordingsList.innerHTML = '<p class="empty-state">Sin archivos para esta fecha.</p>';
        return;
      }
      d.files.forEach((file) => {
        const row = recordingRowTpl.content.cloneNode(true);
        row.querySelector('.rec-time').textContent = file.name.replace('.mp4', '');
        row.querySelector('.rec-size').textContent = formatBytes(file.sizeBytes);

        const downloadLink = row.querySelector('a');
        downloadLink.href = `/api/download/${camera}/${date}/${file.name}`;

        const deleteBtn = row.querySelector('button');
        deleteBtn.addEventListener('click', () => deleteRecording(camera, date, file.name));

        recordingsList.appendChild(row);
      });
    });
}

function deleteRecording(camera, date, file) {
  if (!confirm(`¿Borrar ${file}? Esta acción no se puede deshacer.`)) return;
  fetch(`/api/recordings/${camera}/${date}/${file}`, { method: 'DELETE' })
    .then((r) => r.json())
    .then(() => {
      loadFiles(camera, date);
      loadStorage();
    });
}

camSelect.addEventListener('change', () => loadDates(camSelect.value));
dateSelect.addEventListener('change', () => loadFiles(camSelect.value, dateSelect.value));

// ---------------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------------
loadStorage();
loadCameras();
setInterval(loadStorage, 30000);
setInterval(loadCameras, 20000);
