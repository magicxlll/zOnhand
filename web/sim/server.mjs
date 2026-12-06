#!/usr/bin/env node
/**
 * zOnhand Web Live Simulator Server (Method 1)
 * Zero external npm dependencies — pure Node built-ins.
 * Bridges headless `zonhand_sim --web-bridge <port>` <-> Browser / Android Chrome PWA.
 */

import http from 'node:http';
import net from 'node:net';
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
import zlib from 'node:zlib';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const ROOT_DIR = path.resolve(__dirname, '../..');
const SIM_DIR = path.join(ROOT_DIR, 'sim/zonhand-sim');
const SIM_BIN = path.join(SIM_DIR, 'zonhand_sim');
const SD_DIR = path.join(SIM_DIR, 'storage/sdcard');
const BOOKS_DIR = path.join(SD_DIR, 'books');
const ALT_BOOKS_DIR = path.join(SIM_DIR, 'storage/books');
const FONTS_DIR = path.join(SD_DIR, 'fonts');

const args = process.argv.slice(2);
let PORT = Number(process.env.PORT || 8765);
let ENABLE_BACKENDS = true;
let MAC_AUDIO = false;
let NVS_DIR = process.env.ZONHAND_NVS_DIR || '';
let TUNNEL_URL = '';

for (let i = 0; i < args.length; i++) {
  if ((args[i] === '--port' || args[i] === '-p') && args[i + 1]) {
    PORT = Number(args[++i]);
  } else if (args[i] === '--no-backends') {
    ENABLE_BACKENDS = false;
  } else if (args[i] === '--mac-audio') {
    MAC_AUDIO = true;
  } else if (args[i] === '--nvs-dir' && args[i + 1]) {
    NVS_DIR = path.resolve(args[++i]);
  } else if (args[i] === '--tunnel-url' && args[i + 1]) {
    TUNNEL_URL = String(args[++i]);
  }
}

const IPC_FRAME_GRAY8_ZLIB = 0x01;
const IPC_AUDIO_PCM16 = 0x02;
const IPC_STATE_JSON = 0x03;

const STATIC_FILES = new Map([
  ['/', { file: 'index.html', mime: 'text/html; charset=utf-8' }],
  ['/index.html', { file: 'index.html', mime: 'text/html; charset=utf-8' }],
  ['/style.css', { file: 'style.css', mime: 'text/css; charset=utf-8' }],
  ['/app.js', { file: 'app.js', mime: 'application/javascript; charset=utf-8' }],
  ['/manifest.webmanifest', { file: 'manifest.webmanifest', mime: 'application/manifest+json; charset=utf-8' }],
  ['/icon.svg', { file: 'icon.svg', mime: 'image/svg+xml' }],
  ['/sw.js', { file: 'sw.js', mime: 'application/javascript; charset=utf-8' }],
]);

const ALLOWED_UPLOAD_EXTS = new Set([
  '.epub', '.txt', '.cbz', '.pdf', '.mobi', '.azw3', '.fb2', '.md',
  '.mp3', '.json', '.ttf', '.otf',
]);

let ipcPort = 0;
let ipcSocket = null;
let ipcRxBuf = Buffer.alloc(0);
let simProc = null;
let gatewayProc = null;
let inkProc = null;
let shuttingDown = false;

let latestFramePacket = null; // Buffer: [0x01][12B header][zlib]
let latestState = {
  w: 684,
  h: 1216,
  rotation: 0,
  frontlight: { enabled: false, brightness: 50, warmth: 50 },
  wifiOnline: true,
  ghosting: false,
  waveform: false,
  sharpness: true,
  inReader: false,
  version: '2.0.0-zn',
  debugBuild: 'zOnhand v0.0.10',
};
let frameSeq = 0;
const logRing = [];
const LOG_RING_MAX = 300;
const wsClients = new Set();

function pushLog(stream, line) {
  const clean = String(line).replace(/\r$/, '');
  if (!clean) return;
  const entry = { t: 'log', ts: Date.now(), stream, line: clean };
  logRing.push(entry);
  if (logRing.length > LOG_RING_MAX) logRing.shift();
  wsBroadcastJson(entry);
}

function attachLineLogger(child, prefix, streamName) {
  let rem = '';
  const target = streamName === 'err' ? child.stderr : child.stdout;
  if (!target) return;
  target.on('data', (chunk) => {
    rem += chunk.toString('utf8');
    const lines = rem.split('\n');
    rem = lines.pop() ?? '';
    for (const ln of lines) {
      pushLog(streamName, prefix ? `${prefix} ${ln}` : ln);
    }
  });
  target.on('end', () => {
    if (rem) pushLog(streamName, prefix ? `${prefix} ${rem}` : rem);
  });
}

function getLanUrls() {
  const ifaces = os.networkInterfaces();
  const urls = [];
  for (const entries of Object.values(ifaces)) {
    if (!entries) continue;
    for (const e of entries) {
      if (e.family === 'IPv4' && !e.internal && e.address) {
        urls.push(`http://${e.address}:${PORT}`);
      }
    }
  }
  return urls;
}

/* ---- Zero-dependency CRC32 & Gray8 PNG encoder ---- */
const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) {
      c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    }
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) {
    c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  }
  return (c ^ 0xffffffff) >>> 0;
}

function pngChunk(type, data) {
  const len = Buffer.allocUnsafe(4);
  len.writeUInt32BE(data.length, 0);
  const typeBuf = Buffer.from(type, 'ascii');
  const crcBuf = Buffer.allocUnsafe(4);
  const combined = Buffer.concat([typeBuf, data]);
  crcBuf.writeUInt32BE(crc32(combined), 0);
  return Buffer.concat([len, combined, crcBuf]);
}

function encodeGray8Png(gray, w, h) {
  const ihdr = Buffer.allocUnsafe(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8; // 8-bit
  ihdr[9] = 0; // grayscale
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;

  const stride = w + 1;
  const raw = Buffer.allocUnsafe(stride * h);
  for (let y = 0; y < h; y++) {
    raw[y * stride] = 0; // filter None
    gray.copy(raw, y * stride + 1, y * w, (y + 1) * w);
  }
  const idat = zlib.deflateSync(raw, { level: 3 });
  return Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    pngChunk('IHDR', ihdr),
    pngChunk('IDAT', idat),
    pngChunk('IEND', Buffer.alloc(0)),
  ]);
}

/* ---- Minimal RFC 6455 WebSocket Engine ---- */
function wsBuildFrame(opcode, payloadBuf) {
  const payload = Buffer.isBuffer(payloadBuf) ? payloadBuf : Buffer.from(payloadBuf);
  const len = payload.length;
  let hdr;
  if (len < 126) {
    hdr = Buffer.allocUnsafe(2);
    hdr[0] = 0x80 | opcode;
    hdr[1] = len;
  } else if (len < 65536) {
    hdr = Buffer.allocUnsafe(4);
    hdr[0] = 0x80 | opcode;
    hdr[1] = 126;
    hdr.writeUInt16BE(len, 2);
  } else {
    hdr = Buffer.allocUnsafe(10);
    hdr[0] = 0x80 | opcode;
    hdr[1] = 127;
    hdr.writeUInt32BE(Math.floor(len / 0x100000000), 2);
    hdr.writeUInt32BE(len >>> 0, 6);
  }
  return Buffer.concat([hdr, payload]);
}

function wsSend(client, opcode, payload) {
  if (!client || client.closed || client.socket.destroyed || !client.socket.writable) return;
  try {
    const frame = wsBuildFrame(opcode, payload);
    client.socket.write(frame);
  } catch {
    client.closed = true;
    wsClients.delete(client);
  }
}

function wsBroadcastJson(obj) {
  if (wsClients.size === 0) return;
  const frame = wsBuildFrame(0x1, Buffer.from(JSON.stringify(obj), 'utf8'));
  for (const c of wsClients) {
    if (!c.closed && c.socket.writable) {
      try {
        c.socket.write(frame);
      } catch {
        c.closed = true;
        wsClients.delete(c);
      }
    }
  }
}

function wsBroadcastBinary(buf) {
  if (wsClients.size === 0) return;
  const frame = wsBuildFrame(0x2, buf);
  for (const c of wsClients) {
    if (!c.closed && c.socket.writable) {
      try {
        c.socket.write(frame);
      } catch {
        c.closed = true;
        wsClients.delete(c);
      }
    }
  }
}

function handleWsData(client, chunk) {
  client.rx = Buffer.concat([client.rx, chunk]);
  while (client.rx.length >= 2) {
    const b0 = client.rx[0];
    const b1 = client.rx[1];
    const opcode = b0 & 0x0f;
    const masked = (b1 & 0x80) !== 0;
    let payloadLen = b1 & 0x7f;
    let offset = 2;

    if (payloadLen === 126) {
      if (client.rx.length < 4) return;
      payloadLen = client.rx.readUInt16BE(2);
      offset = 4;
    } else if (payloadLen === 127) {
      if (client.rx.length < 10) return;
      const hi = client.rx.readUInt32BE(2);
      const lo = client.rx.readUInt32BE(6);
      payloadLen = hi * 0x100000000 + lo;
      offset = 10;
    }

    if (payloadLen > 1024 * 1024) {
      client.socket.destroy();
      return;
    }

    const maskLen = masked ? 4 : 0;
    if (client.rx.length < offset + maskLen + payloadLen) return;

    let payload = client.rx.subarray(offset + maskLen, offset + maskLen + payloadLen);
    if (masked) {
      const mask = client.rx.subarray(offset, offset + 4);
      const unmasked = Buffer.allocUnsafe(payloadLen);
      for (let i = 0; i < payloadLen; i++) {
        unmasked[i] = payload[i] ^ mask[i & 3];
      }
      payload = unmasked;
    }

    client.rx = client.rx.subarray(offset + maskLen + payloadLen);

    if (opcode === 0x8) {
      wsSend(client, 0x8, Buffer.alloc(0));
      client.closed = true;
      client.socket.end();
      wsClients.delete(client);
      return;
    } else if (opcode === 0x9) {
      wsSend(client, 0xA, payload);
    } else if (opcode === 0x1 || opcode === 0x0) {
      const text = payload.toString('utf8').trim();
      if (text) sendCmdToSim(text);
    }
  }
}

function sendCmdToSim(jsonText) {
  if (!ipcSocket || ipcSocket.destroyed || !ipcSocket.writable) return false;
  try {
    const clean = jsonText.replace(/[\r\n]+/g, ' ');
    ipcSocket.write(`${clean}\n`);
    return true;
  } catch {
    return false;
  }
}

/* ---- Local Backend Supervision (Z-Hub + Ink Space) ---- */
function isPortOpen(port) {
  return new Promise((resolve) => {
    const sock = net.createConnection({ host: '127.0.0.1', port }, () => {
      sock.destroy();
      resolve(true);
    });
    sock.on('error', () => resolve(false));
    sock.setTimeout(350, () => {
      sock.destroy();
      resolve(false);
    });
  });
}

async function ensureBackends() {
  if (!ENABLE_BACKENDS) return;

  const gwScript = path.join(ROOT_DIR, 'gateway/zhub-eink-gateway/local_server.mjs');
  if (fs.existsSync(gwScript) && !(await isPortOpen(8787))) {
    gatewayProc = spawn(process.execPath, [gwScript], {
      cwd: path.dirname(gwScript),
      env: { ...process.env, PORT: '8787' },
      stdio: ['ignore', 'pipe', 'pipe'],
    });
    attachLineLogger(gatewayProc, '[Z-Hub]', 'out');
    pushLog('out', '[WebSim] Started local Z-Hub Gateway on 127.0.0.1:8787');
  }

  const inkScript = path.join(ROOT_DIR, 'server/ink-space-worker/local_server.mjs');
  if (fs.existsSync(inkScript) && !(await isPortOpen(8788))) {
    inkProc = spawn(process.execPath, [inkScript], {
      cwd: path.dirname(inkScript),
      env: {
        ...process.env,
        PORT: '8788',
        SEED_DEMO: '1',
        INK_SPACE_MEMORY: '1',
        INK_SPACE_DISABLE_COOLDOWN: '1',
      },
      stdio: ['ignore', 'pipe', 'pipe'],
    });
    attachLineLogger(inkProc, '[InkWorker]', 'out');
    pushLog('out', '[WebSim] Started local Ink Space Worker on 127.0.0.1:8788');
  }
}

function ensureStorageDirs() {
  for (const dir of [
    SD_DIR,
    BOOKS_DIR,
    ALT_BOOKS_DIR,
    path.join(SD_DIR, 'comics'),
    path.join(SD_DIR, 'voices'),
    path.join(SD_DIR, 'pictures'),
    FONTS_DIR,
  ]) {
    fs.mkdirSync(dir, { recursive: true });
  }
  const sampleBook = path.join(BOOKS_DIR, '01_de_men_phieu_luu_ky.txt');
  if (!fs.existsSync(sampleBook)) {
    fs.writeFileSync(
      sampleBook,
      'Dế Mèn Phiêu Lưu Ký\n\n' +
      'Chương 1: Bài học đường đời đầu tiên.\n\n' +
      'Tôi sống độc lập từ thuở bé. Ấy là tục lệ lâu đời trong họ nhà dế chúng tôi.\n',
      'utf8',
    );
  }
}

/* ---- IPC Server & zonhand_sim Child Lifecycle ---- */
function handleIpcFrame(type, payload) {
  if (type === IPC_FRAME_GRAY8_ZLIB) {
    if (payload.length < 12) return;
    const packet = Buffer.concat([Buffer.from([IPC_FRAME_GRAY8_ZLIB]), payload]);
    latestFramePacket = packet;
    frameSeq += 1;
    wsBroadcastBinary(packet);
  } else if (type === IPC_AUDIO_PCM16) {
    if (payload.length <= 4) return;
    const packet = Buffer.concat([Buffer.from([IPC_AUDIO_PCM16]), payload]);
    wsBroadcastBinary(packet);
  } else if (type === IPC_STATE_JSON) {
    try {
      latestState = JSON.parse(payload.toString('utf8'));
      wsBroadcastJson({ t: 'state', data: latestState });
    } catch {
      // ignore malformed state
    }
  }
}

const ipcServer = net.createServer((sock) => {
  if (ipcSocket && !ipcSocket.destroyed) {
    ipcSocket.destroy();
  }
  sock.setNoDelay(true);
  ipcSocket = sock;
  ipcRxBuf = Buffer.alloc(0);
  pushLog('out', '[WebSim] IPC bridge connected to zonhand_sim');

  sock.on('data', (chunk) => {
    ipcRxBuf = Buffer.concat([ipcRxBuf, chunk]);
    while (ipcRxBuf.length >= 5) {
      const type = ipcRxBuf[0];
      const len = ipcRxBuf.readUInt32BE(1);
      if (len > 4 * 1024 * 1024) {
        sock.destroy();
        return;
      }
      if (ipcRxBuf.length < 5 + len) return;
      const payload = Buffer.from(ipcRxBuf.subarray(5, 5 + len));
      ipcRxBuf = ipcRxBuf.subarray(5 + len);
      handleIpcFrame(type, payload);
    }
  });

  sock.on('close', () => {
    if (ipcSocket === sock) ipcSocket = null;
  });
  sock.on('error', () => {
    if (ipcSocket === sock) ipcSocket = null;
  });
});

function spawnSim() {
  if (shuttingDown) return;
  if (!fs.existsSync(SIM_BIN)) {
    throw new Error(`Missing simulator binary: ${SIM_BIN}. Run make -C sim/zonhand-sim first.`);
  }
  ensureStorageDirs();
  if (NVS_DIR) fs.mkdirSync(NVS_DIR, { recursive: true });

  const env = {
    ...process.env,
    ZONHAND_SIM_NO_SDL_AUDIO: MAC_AUDIO ? '0' : '1',
  };
  if (NVS_DIR) env.ZONHAND_NVS_DIR = NVS_DIR;

  pushLog('out', `[WebSim] Launching zonhand_sim --web-bridge ${ipcPort}`);
  simProc = spawn(SIM_BIN, ['--web-bridge', String(ipcPort)], {
    cwd: SIM_DIR,
    env,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  attachLineLogger(simProc, '', 'out');
  simProc.on('exit', (code, sig) => {
    pushLog('err', `[WebSim] zonhand_sim exited (code=${code}, sig=${sig})`);
    simProc = null;
    if (!shuttingDown && ipcSocket) {
      ipcSocket.destroy();
      ipcSocket = null;
    }
  });
}

async function restartSim(wipeNvs) {
  if (simProc && !simProc.killed) {
    const old = simProc;
    simProc = null;
    await new Promise((resolve) => {
      const t = setTimeout(() => {
        try { old.kill('SIGKILL'); } catch {}
        resolve();
      }, 1500);
      old.once('exit', () => {
        clearTimeout(t);
        resolve();
      });
      try { old.kill('SIGTERM'); } catch {}
    });
  }
  if (wipeNvs) {
    const nvsTarget = NVS_DIR || path.join(SIM_DIR, 'storage/nvs');
    fs.rmSync(nvsTarget, { recursive: true, force: true });
    fs.mkdirSync(nvsTarget, { recursive: true });
    pushLog('out', `[WebSim] Cleared NVS directory: ${nvsTarget}`);
  }
  latestFramePacket = null;
  spawnSim();
}

/* ---- HTTP Server ---- */
function sendJson(res, status, obj) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8');
  res.writeHead(status, {
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': body.length,
    'Cache-Control': 'no-store',
  });
  res.end(body);
}

function listFilesIn(dir) {
  if (!fs.existsSync(dir)) return [];
  const items = [];
  for (const name of fs.readdirSync(dir)) {
    if (name.startsWith('.')) continue;
    const full = path.join(dir, name);
    try {
      const st = fs.statSync(full);
      if (st.isFile()) {
        items.push({ name, size: st.size, mtimeMs: Math.round(st.mtimeMs) });
      }
    } catch {}
  }
  items.sort((a, b) => a.name.localeCompare(b.name, 'vi'));
  return items;
}

const server = http.createServer((req, res) => {
  const reqUrl = new URL(req.url || '/', `http://${req.headers.host || '127.0.0.1'}`);
  const pathname = reqUrl.pathname;

  if (req.method === 'GET' && STATIC_FILES.has(pathname)) {
    const spec = STATIC_FILES.get(pathname);
    const full = path.join(__dirname, spec.file);
    if (!fs.existsSync(full)) {
      res.writeHead(404);
      res.end('Not found');
      return;
    }
    const data = fs.readFileSync(full);
    res.writeHead(200, {
      'Content-Type': spec.mime,
      'Content-Length': data.length,
      'Cache-Control': 'no-store',
    });
    res.end(data);
    return;
  }

  if (req.method === 'GET' && pathname === '/api/health') {
    sendJson(res, 200, {
      ok: true,
      simRunning: Boolean(simProc && !simProc.killed),
      ipcConnected: Boolean(ipcSocket && !ipcSocket.destroyed),
      clients: wsClients.size,
      frameSeq,
      state: latestState,
      lanUrls: getLanUrls(),
      tunnelUrl: process.env.ZONHAND_TUNNEL_URL || TUNNEL_URL || '',
      version: '2.0.0-zn',
      debugBuild: 'zOnhand v0.0.10',
    });
    return;
  }

  if (req.method === 'GET' && pathname === '/api/screenshot.png') {
    if (!latestFramePacket || latestFramePacket.length <= 13) {
      sendJson(res, 503, { error: 'No framebuffer ready yet' });
      return;
    }
    try {
      const w = latestFramePacket.readUInt16BE(1);
      const h = latestFramePacket.readUInt16BE(3);
      const gray = zlib.inflateSync(latestFramePacket.subarray(13));
      if (gray.length < w * h) {
        sendJson(res, 500, { error: 'Incomplete frame' });
        return;
      }
      const png = encodeGray8Png(gray.subarray(0, w * h), w, h);
      res.writeHead(200, {
        'Content-Type': 'image/png',
        'Content-Length': png.length,
        'Content-Disposition': `inline; filename="zonhand-screen-${w}x${h}.png"`,
        'Cache-Control': 'no-store',
      });
      res.end(png);
    } catch (err) {
      sendJson(res, 500, { error: String(err.message || err) });
    }
    return;
  }

  if (req.method === 'GET' && pathname === '/api/books') {
    sendJson(res, 200, {
      books: listFilesIn(BOOKS_DIR),
      fonts: listFilesIn(FONTS_DIR),
    });
    return;
  }

  if (req.method === 'POST' && pathname === '/api/upload') {
    const rawName = reqUrl.searchParams.get('name') || '';
    const base = path.basename(rawName).replace(/[\x00-\x1f/\\:*?"<>|]/g, '_').trim();
    const ext = path.extname(base).toLowerCase();
    if (!base || base.startsWith('.') || base.includes('..') || !ALLOWED_UPLOAD_EXTS.has(ext)) {
      sendJson(res, 400, { error: 'Tên tệp hoặc định dạng không hợp lệ (.epub, .txt, .cbz, .pdf, .mobi, .azw3, .fb2, .md, .mp3, .ttf, .otf)' });
      return;
    }

    const MAX_BYTES = 64 * 1024 * 1024;
    const chunks = [];
    let total = 0;
    let aborted = false;

    req.on('data', (chunk) => {
      total += chunk.length;
      if (total > MAX_BYTES) {
        aborted = true;
        sendJson(res, 413, { error: 'Tệp vượt quá giới hạn 64 MB' });
        req.destroy();
        return;
      }
      chunks.push(chunk);
    });

    req.on('end', () => {
      if (aborted) return;
      const body = Buffer.concat(chunks);
      const isFont = ext === '.ttf' || ext === '.otf';
      const targetDir = isFont ? FONTS_DIR : BOOKS_DIR;
      fs.mkdirSync(targetDir, { recursive: true });
      const dest = path.join(targetDir, base);
      fs.writeFileSync(dest, body);
      if (!isFont) {
        fs.mkdirSync(ALT_BOOKS_DIR, { recursive: true });
        fs.writeFileSync(path.join(ALT_BOOKS_DIR, base), body);
      }
      pushLog('out', `[WebSim Upload] Saved ${base} (${body.length} bytes)`);
      sendCmdToSim(JSON.stringify({ t: 'file_added' }));
      sendJson(res, 200, {
        ok: true,
        name: base,
        size: body.length,
        dest: isFont ? `/sdcard/fonts/${base}` : `/sdcard/books/${base}`,
      });
    });
    return;
  }

  if (req.method === 'POST' && pathname === '/api/reset-sim') {
    const wipeNvs = reqUrl.searchParams.get('wipeNvs') === '1';
    restartSim(wipeNvs)
      .then(() => sendJson(res, 200, { ok: true, wipeNvs }))
      .catch((err) => sendJson(res, 500, { error: String(err.message || err) }));
    return;
  }

  res.writeHead(404);
  res.end('Not found');
});

server.on('upgrade', (req, socket) => {
  const reqUrl = new URL(req.url || '/', `http://${req.headers.host || '127.0.0.1'}`);
  if (reqUrl.pathname !== '/ws') {
    socket.destroy();
    return;
  }
  const key = req.headers['sec-websocket-key'];
  if (!key) {
    socket.destroy();
    return;
  }
  const accept = crypto
    .createHash('sha1')
    .update(`${key}258EAFA5-E914-47DA-95CA-C5AB0DC85B11`)
    .digest('base64');

  socket.write(
    'HTTP/1.1 101 Switching Protocols\r\n' +
    'Upgrade: websocket\r\n' +
    'Connection: Upgrade\r\n' +
    `Sec-WebSocket-Accept: ${accept}\r\n\r\n`
  );
  socket.setNoDelay(true);

  const client = { socket, rx: Buffer.alloc(0), closed: false };
  wsClients.add(client);

  // Immediately hydrate newly joined phone/browser with current state, screen frame & recent logs
  wsSend(client, 0x1, Buffer.from(JSON.stringify({ t: 'state', data: latestState }), 'utf8'));
  if (latestFramePacket) {
    wsSend(client, 0x2, latestFramePacket);
  }
  for (const logEntry of logRing.slice(-60)) {
    wsSend(client, 0x1, Buffer.from(JSON.stringify(logEntry), 'utf8'));
  }

  socket.on('data', (chunk) => handleWsData(client, chunk));
  socket.on('close', () => {
    client.closed = true;
    wsClients.delete(client);
  });
  socket.on('error', () => {
    client.closed = true;
    wsClients.delete(client);
  });
});

// Keep-alive PING every 25s (prevents mobile 4G/Cloudflare idle disconnects)
const pingTimer = setInterval(() => {
  for (const c of wsClients) {
    wsSend(c, 0x9, Buffer.alloc(0));
  }
}, 25000);
pingTimer.unref();

async function shutdown() {
  if (shuttingDown) return;
  shuttingDown = true;
  clearInterval(pingTimer);
  for (const c of wsClients) {
    try { c.socket.destroy(); } catch {}
  }
  wsClients.clear();
  for (const child of [simProc, gatewayProc, inkProc]) {
    if (child && !child.killed) {
      try { child.kill('SIGTERM'); } catch {}
    }
  }
  try { ipcServer.close(); } catch {}
  try { server.close(); } catch {}
  setTimeout(() => process.exit(0), 250).unref();
}

process.on('SIGINT', shutdown);
process.on('SIGTERM', shutdown);

async function main() {
  await ensureBackends();
  await new Promise((resolve) => ipcServer.listen(0, '127.0.0.1', resolve));
  ipcPort = ipcServer.address().port;
  spawnSim();

  await new Promise((resolve) => server.listen(PORT, '0.0.0.0', resolve));
  const addr = server.address();
  PORT = typeof addr === 'object' && addr ? addr.port : PORT;
  console.log(`zOnhand Web Live Simulator listening on http://127.0.0.1:${PORT}`);
  for (const url of getLanUrls()) {
    console.log(`LAN URL: ${url}`);
  }
}

main().catch((err) => {
  console.error('[WebSim] Fatal startup error:', err);
  process.exit(1);
});
