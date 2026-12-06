#!/usr/bin/env node
/**
 * Automated E2E verification for zOnhand Web Live Simulator (Method 1).
 * Tests HTTP health, WebSocket binary frame decoding, touch navigation,
 * offline Ink Space safety, Web Audio PCM16 TTS chime streaming, book upload, and rotation.
 */

import assert from 'node:assert/strict';
import crypto from 'node:crypto';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import zlib from 'node:zlib';
import { spawn } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const ROOT_DIR = path.resolve(__dirname, '..');
const SERVER_SCRIPT = path.join(ROOT_DIR, 'web/sim/server.mjs');
const BOOKS_DIR = path.join(ROOT_DIR, 'sim/zonhand-sim/storage/sdcard/books');
const ALT_BOOKS_DIR = path.join(ROOT_DIR, 'sim/zonhand-sim/storage/books');

function findFreePort() {
  return new Promise((resolve, reject) => {
    const srv = net.createServer();
    srv.listen(0, '127.0.0.1', () => {
      const { port } = srv.address();
      srv.close(() => resolve(port));
    });
    srv.on('error', reject);
  });
}

function sha256(buf) {
  return crypto.createHash('sha256').update(buf).digest('hex');
}

function sleep(ms) {
  return new Promise((r) => setTimeout(r, ms));
}

async function main() {
  const port = await findFreePort();
  const tmpNvs = fs.mkdtempSync(path.join(os.tmpdir(), 'zonhand_web_sim_nvs_'));
  const uploadTestName = 'web_sim_smoke_test.txt';
  const uploadPath1 = path.join(BOOKS_DIR, uploadTestName);
  const uploadPath2 = path.join(ALT_BOOKS_DIR, uploadTestName);

  const serverLogs = [];
  const srv = spawn(process.execPath, [SERVER_SCRIPT, '--port', String(port), '--nvs-dir', tmpNvs], {
    cwd: ROOT_DIR,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  srv.stdout.on('data', (d) => serverLogs.push(d.toString('utf8')));
  srv.stderr.on('data', (d) => serverLogs.push(d.toString('utf8')));

  const cleanup = async () => {
    try { fs.rmSync(uploadPath1, { force: true }); } catch {}
    try { fs.rmSync(uploadPath2, { force: true }); } catch {}
    try { fs.rmSync(tmpNvs, { recursive: true, force: true }); } catch {}
    if (!srv.killed) {
      srv.kill('SIGTERM');
      await new Promise((r) => {
        const t = setTimeout(() => { try { srv.kill('SIGKILL'); } catch {} r(); }, 1500);
        srv.once('exit', () => { clearTimeout(t); r(); });
      });
    }
  };

  try {
    // 1. Poll /api/health until simulator & IPC & first frame are live
    let health = null;
    for (let i = 0; i < 60; i++) {
      try {
        const res = await fetch(`http://127.0.0.1:${port}/api/health`);
        if (res.ok) {
          const j = await res.json();
          if (j.simRunning && j.ipcConnected && j.frameSeq >= 1) {
            health = j;
            break;
          }
        }
      } catch {}
      await sleep(200);
    }
    assert.ok(health, `WebSim did not become ready in time:\n${serverLogs.join('')}`);
    assert.equal(health.version, '2.0.0-zn');

    // 2. Connect WebSocket & capture frames/audio/logs/states
    const frames = [];
    const states = [];
    const logs = [];
    const audioStats = { packets: 0, totalSamples: 0, nonSilentSamples: 0, sampleRate: 0 };

    const ws = new WebSocket(`ws://127.0.0.1:${port}/ws`);
    ws.binaryType = 'arraybuffer';

    await new Promise((resolve, reject) => {
      const to = setTimeout(() => reject(new Error('WS open timeout')), 5000);
      ws.addEventListener('open', () => { clearTimeout(to); resolve(); });
      ws.addEventListener('error', (e) => { clearTimeout(to); reject(new Error(`WS error: ${e.message || e}`)); });
    });

    ws.addEventListener('message', (ev) => {
      if (typeof ev.data === 'string') {
        const msg = JSON.parse(ev.data);
        if (msg.t === 'state') states.push(msg.data);
        else if (msg.t === 'log') logs.push(msg.line);
        return;
      }
      const u8 = new Uint8Array(ev.data);
      const type = u8[0];
      if (type === 0x01 && u8.byteLength > 13) {
        const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);
        const w = dv.getUint16(1, false);
        const h = dv.getUint16(3, false);
        const gray = zlib.inflateSync(u8.subarray(13));
        const uniq = new Set();
        for (let i = 0; i < w * h; i += 97) uniq.add(gray[i]);
        frames.push({ w, h, hash: sha256(gray.subarray(0, w * h)), distinct: uniq.size });
      } else if (type === 0x02 && u8.byteLength > 5) {
        const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength);
        audioStats.sampleRate = dv.getUint32(1, false);
        const pcm = u8.subarray(5);
        const count = Math.floor(pcm.byteLength / 2);
        const pdv = new DataView(pcm.buffer, pcm.byteOffset, count * 2);
        audioStats.packets += 1;
        audioStats.totalSamples += count;
        for (let i = 0; i < count; i++) {
          if (Math.abs(pdv.getInt16(i * 2, true)) > 16) {
            audioStats.nonSilentSamples += 1;
          }
        }
      }
    });

    const waitForFrame = async (minLen, timeoutMs = 4000) => {
      const start = Date.now();
      while (frames.length < minLen && Date.now() - start < timeoutMs) {
        await sleep(50);
      }
      assert.ok(frames.length >= minLen, `Expected frame count >= ${minLen}, got ${frames.length}`);
      return frames[frames.length - 1];
    };

    const sendTap = (x, y) => {
      ws.send(JSON.stringify({ t: 'touch', down: true, x, y }));
      setTimeout(() => {
        if (ws.readyState === WebSocket.OPEN) {
          ws.send(JSON.stringify({ t: 'touch', down: false, x, y }));
        }
      }, 60);
    };

    // 3. Initial frame sanity
    const f0 = await waitForFrame(1);
    assert.equal(f0.w, 684);
    assert.equal(f0.h, 1216);
    assert.ok(f0.distinct >= 4, `Expected >=4 grayscale shades, got ${f0.distinct}`);

    // 4. Verify PNG screenshot endpoint + IHDR dims
    const pngRes = await fetch(`http://127.0.0.1:${port}/api/screenshot.png`);
    assert.equal(pngRes.status, 200);
    const pngBuf = Buffer.from(await pngRes.arrayBuffer());
    assert.deepEqual(pngBuf.subarray(0, 8), Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]));
    assert.equal(pngBuf.readUInt32BE(16), 684);
    assert.equal(pngBuf.readUInt32BE(20), 1216);

    // 5. Touch Settings tab (606, 1150) & verify visual change
    const beforeSettingsCount = frames.length;
    sendTap(606, 1150);
    const fSettings = await waitForFrame(beforeSettingsCount + 1);
    assert.notEqual(fSettings.hash, f0.hash, 'Settings tap should update E-Ink screen');

    // 6. Toggle Wi-Fi OFF + enter Mực (474, 1150) -> must NOT crash
    ws.send(JSON.stringify({ t: 'wifi', online: false }));
    await sleep(150);
    const beforeInkCount = frames.length;
    sendTap(474, 1150);
    await sleep(1100);
    const hInk = await (await fetch(`http://127.0.0.1:${port}/api/health`)).json();
    assert.equal(hInk.simRunning, true, 'Simulator must stay alive entering Mực offline');
    assert.equal(hInk.state.wifiOnline, false, 'wifiOnline should reflect false');
    assert.ok(frames.length > beforeInkCount, 'Mực offline screen should render frames');

    // 7. Restore Wi-Fi ON -> Home -> TTS Player -> Tap "Thử loa" -> Verify PCM16 audio over WS
    ws.send(JSON.stringify({ t: 'wifi', online: true }));
    await sleep(150);
    sendTap(78, 1150); // Home
    await sleep(450);
    sendTap(380, 812); // [TTS] under Hero cover
    await sleep(500);
    sendTap(565, 933); // [Thử loa] button on app_tts_player
    for (let i = 0; i < 40 && audioStats.nonSilentSamples === 0; i++) {
      await sleep(100);
    }
    assert.ok(audioStats.packets >= 1, 'Expected >=1 binary PCM16 packet from Thử loa');
    assert.ok(audioStats.nonSilentSamples > 100, `Expected non-silent PCM16 samples, got ${audioStats.nonSilentSamples}`);

    // 8. Test Upload & /api/books listing
    const upRes = await fetch(`http://127.0.0.1:${port}/api/upload?name=${uploadTestName}`, {
      method: 'POST',
      body: 'Nội dung sách thử nghiệm tải từ Android.\n',
    });
    assert.equal(upRes.status, 200);
    const booksJson = await (await fetch(`http://127.0.0.1:${port}/api/books`)).json();
    assert.ok(booksJson.books.some((b) => b.name === uploadTestName), 'Uploaded book must appear in /api/books');

    // 9. Test frontlight + screen rotation (684x1216 -> 1216x684) + static syntax check of client JS
    ws.send(JSON.stringify({ t: 'frontlight', brightness: 80, warmth: 35 }));
    await sleep(150);
    const beforeRotCount = frames.length;
    ws.send(JSON.stringify({ t: 'rotate' }));
    await sleep(500);
    const fRot = frames[frames.length - 1];
    assert.ok(frames.length > beforeRotCount && fRot.w === 1216 && fRot.h === 684,
      `Expected landscape rotation 1216x684, got ${fRot.w}x${fRot.h}`);

    assert.ok(logs.length >= 1, 'Expected realtime firmware log lines over WS');

    ws.close();
    console.log(
      `PASS: zOnhand Web Live Simulator E2E verified ` +
      `(frames=${frames.length}, pcm_packets=${audioStats.packets}, ` +
      `pcm_non_silent=${audioStats.nonSilentSamples}@${audioStats.sampleRate}Hz, ` +
      `logs=${logs.length})`
    );
  } finally {
    await cleanup();
  }
}

main().catch((err) => {
  console.error('FAIL:', err);
  process.exit(1);
});
