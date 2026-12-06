/* zOnhand Web Live Simulator Client (Android Chrome + Desktop) */

(() => {
  'use strict';

  const MSG_FRAME_GRAY8_ZLIB = 0x01;
  const MSG_AUDIO_PCM16 = 0x02;

  const canvas = document.getElementById('epd-canvas');
  const ctx = canvas.getContext('2d', { alpha: false });
  const flOverlay = document.getElementById('fl-overlay');
  const touchRipple = document.getElementById('touch-ripple');
  const connPill = document.getElementById('conn-pill');
  const connText = document.getElementById('conn-text');
  const verBadge = document.getElementById('ver-badge');

  const btnAudio = document.getElementById('btn-audio');
  const audioLabel = document.getElementById('audio-label');
  const btnWifi = document.getElementById('btn-wifi');
  const wifiLabel = document.getElementById('wifi-label');
  const btnScale = document.getElementById('btn-scale');
  const scaleLabel = document.getElementById('scale-label');
  const btnLogs = document.getElementById('btn-logs');
  const btnTools = document.getElementById('btn-tools');

  const toolsDialog = document.getElementById('tools-dialog');
  const logDialog = document.getElementById('log-dialog');
  const logPre = document.getElementById('log-pre');
  const logCode = document.getElementById('log-code');
  const logFilter = document.getElementById('log-filter');

  const chkRealSize = document.getElementById('chk-real-size');
  const rngPhoneDiag = document.getElementById('rng-phone-diag');
  const lblPhoneDiag = document.getElementById('lbl-phone-diag');
  const chkWifi = document.getElementById('chk-wifi');
  const chkFl = document.getElementById('chk-fl');
  const rngFlBright = document.getElementById('rng-fl-bright');
  const lblFlBright = document.getElementById('lbl-fl-bright');
  const rngFlWarm = document.getElementById('rng-fl-warm');
  const lblFlWarm = document.getElementById('lbl-fl-warm');
  const chkSharp = document.getElementById('chk-sharp');
  const chkGhost = document.getElementById('chk-ghost');
  const chkWave = document.getElementById('chk-wave');

  const fileUpload = document.getElementById('file-upload');
  const btnUploadGo = document.getElementById('btn-upload-go');
  const uploadStatus = document.getElementById('upload-status');
  const bookList = document.getElementById('book-list');
  const netUrls = document.getElementById('net-urls');

  const state = {
    w: 684,
    h: 1216,
    rotation: 0,
    wifiOnline: true,
    frontlight: { enabled: false, brightness: 50, warmth: 50 },
    ghosting: false,
    waveform: false,
    sharpness: true,
    realSize: localStorage.getItem('zn_real_size') === '1',
    phoneDiagIn: Number(localStorage.getItem('zn_phone_diag') || '6.4'),
    audioEnabled: localStorage.getItem('zn_audio') !== '0',
  };

  let ws = null;
  let reconnectDelay = 500;
  let imgData = ctx.createImageData(state.w, state.h);
  let frameQueue = Promise.resolve();
  let lastTouchMoveMs = 0;
  let activePointerId = null;

  let audioCtx = null;
  let nextPlayTime = 0;

  const logLines = [];

  /* Fallback for browsers without <dialog closedby="any"> */
  if (!('closedBy' in HTMLDialogElement.prototype)) {
    const isOutside = (e, dlg) => {
      const r = dlg.getBoundingClientRect();
      return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
    };
    for (const dlg of document.querySelectorAll('dialog[closedby="any"]')) {
      let pressedOutside = false;
      dlg.addEventListener('pointerdown', (e) => {
        pressedOutside = isOutside(e, dlg);
      });
      dlg.addEventListener('pointerup', (e) => {
        if (pressedOutside && isOutside(e, dlg)) dlg.close();
      });
    }
  }

  for (const dlg of [toolsDialog, logDialog]) {
    dlg.addEventListener('close', () => {
      dlg.returnValue = '';
    });
  }

  function sendCmd(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(obj));
    }
  }

  function ensureAudioUnlocked() {
    if (!state.audioEnabled) return;
    const AudioCtor = window.AudioContext || window.webkitAudioContext;
    if (!AudioCtor) return;
    if (!audioCtx) {
      audioCtx = new AudioCtor();
    }
    if (audioCtx.state === 'suspended') {
      audioCtx.resume().catch(() => {});
    }
  }

  function enqueuePcm16(sampleRate, pcmBytes) {
    if (!state.audioEnabled) return;
    ensureAudioUnlocked();
    if (!audioCtx || audioCtx.state !== 'running') return;

    const sampleCount = Math.floor(pcmBytes.byteLength / 2);
    if (sampleCount <= 0) return;

    const dv = new DataView(pcmBytes.buffer, pcmBytes.byteOffset, sampleCount * 2);
    const audioBuf = audioCtx.createBuffer(1, sampleCount, sampleRate);
    const ch = audioBuf.getChannelData(0);
    for (let i = 0; i < sampleCount; i++) {
      ch[i] = dv.getInt16(i * 2, true) / 32768;
    }

    const src = audioCtx.createBufferSource();
    src.buffer = audioBuf;
    src.connect(audioCtx.destination);

    const now = audioCtx.currentTime;
    if (nextPlayTime < now + 0.015 || nextPlayTime > now + 0.65) {
      nextPlayTime = now + 0.035;
    }
    src.start(nextPlayTime);
    nextPlayTime += audioBuf.duration;
  }

  async function inflateZlib(compressedBytes) {
    const ds = new DecompressionStream('deflate');
    const stream = new Blob([compressedBytes]).stream().pipeThrough(ds);
    const ab = await new Response(stream).arrayBuffer();
    return new Uint8Array(ab);
  }

  function applyScaleCss() {
    const aspect = state.w / state.h;
    if (state.realSize) {
      const cssDiag = Math.hypot(window.screen.width || 412, window.screen.height || 915);
      const pxPerMm = cssDiag / (state.phoneDiagIn * 25.4);
      const activeWidthMm = state.w > state.h ? 104.0 : 58.5;
      const wPx = Math.max(220, Math.min(window.innerWidth - 20, Math.round(activeWidthMm * pxPerMm)));
      document.documentElement.style.setProperty('--eink-w', `${wPx}px`);
      scaleLabel.textContent = '4.7" 1:1';
      btnScale.classList.add('is-on');
      btnScale.setAttribute('aria-pressed', 'true');
    } else {
      const maxH = Math.max(280, window.innerHeight - 135);
      const maxW = Math.max(240, window.innerWidth - (window.innerWidth >= 760 ? 120 : 20));
      const wPx = Math.round(Math.min(maxW, maxH * aspect, state.w > state.h ? 920 : 500));
      document.documentElement.style.setProperty('--eink-w', `${wPx}px`);
      scaleLabel.textContent = 'Fit';
      btnScale.classList.remove('is-on');
      btnScale.setAttribute('aria-pressed', 'false');
    }
    chkRealSize.checked = state.realSize;
    rngPhoneDiag.value = String(state.phoneDiagIn);
    lblPhoneDiag.textContent = `${state.phoneDiagIn.toFixed(1)}"`;
  }

  function applyStateToUi(next) {
    if (next) {
      if (next.w && next.h && (next.w !== state.w || next.h !== state.h)) {
        state.w = next.w;
        state.h = next.h;
        canvas.width = state.w;
        canvas.height = state.h;
        imgData = ctx.createImageData(state.w, state.h);
        applyScaleCss();
      }
      if (typeof next.rotation === 'number') state.rotation = next.rotation;
      if (typeof next.wifiOnline === 'boolean') state.wifiOnline = next.wifiOnline;
      if (next.frontlight) state.frontlight = next.frontlight;
      if (typeof next.ghosting === 'boolean') state.ghosting = next.ghosting;
      if (typeof next.waveform === 'boolean') state.waveform = next.waveform;
      if (typeof next.sharpness === 'boolean') state.sharpness = next.sharpness;
      if (next.debugBuild) verBadge.textContent = next.debugBuild.replace('zOnhand ', '');
    }

    wifiLabel.textContent = state.wifiOnline ? 'Wi-Fi: ON' : 'Wi-Fi: OFF';
    btnWifi.classList.toggle('is-on', state.wifiOnline);
    btnWifi.classList.toggle('is-off', !state.wifiOnline);
    btnWifi.setAttribute('aria-pressed', String(state.wifiOnline));
    chkWifi.checked = state.wifiOnline;

    audioLabel.textContent = state.audioEnabled ? 'Loa: Bật' : 'Loa: Tắt';
    btnAudio.classList.toggle('is-on', state.audioEnabled);
    btnAudio.classList.toggle('is-off', !state.audioEnabled);
    btnAudio.setAttribute('aria-pressed', String(state.audioEnabled));

    const flOn = Boolean(state.frontlight && state.frontlight.enabled && state.frontlight.brightness > 0);
    const bright = flOn ? Number(state.frontlight.brightness || 0) : 0;
    const warm = Number(state.frontlight ? state.frontlight.warmth : 50);
    const opacity = flOn ? Math.min(0.28, (bright / 100) * 0.24) : 0;
    const r = 255;
    const g = Math.round(252 - (warm / 100) * 52);
    const b = Math.round(245 - (warm / 100) * 125);
    flOverlay.style.setProperty('--fl-opacity', opacity.toFixed(3));
    flOverlay.style.setProperty('--fl-rgb', `${r}, ${g}, ${b}`);

    chkFl.checked = flOn;
    rngFlBright.value = String(state.frontlight?.brightness ?? 50);
    lblFlBright.textContent = `${rngFlBright.value}%`;
    rngFlWarm.value = String(warm);
    lblFlWarm.textContent = `${warm}%`;

    chkSharp.checked = state.sharpness;
    chkGhost.checked = state.ghosting;
    chkWave.checked = state.waveform;
  }

  async function renderFramePacket(packet) {
    if (packet.byteLength <= 13) return;
    const dv = new DataView(packet.buffer, packet.byteOffset, packet.byteLength);
    const w = dv.getUint16(1, false);
    const h = dv.getUint16(3, false);
    if (!w || !h) return;

    const gray = await inflateZlib(packet.subarray(13));
    if (gray.length < w * h) return;

    if (w !== canvas.width || h !== canvas.height) {
      state.w = w;
      state.h = h;
      canvas.width = w;
      canvas.height = h;
      imgData = ctx.createImageData(w, h);
      applyScaleCss();
    }

    const rgba = imgData.data;
    const total = w * h;
    for (let i = 0, p = 0; i < total; i++, p += 4) {
      const g = gray[i];
      rgba[p] = g;
      rgba[p + 1] = g;
      rgba[p + 2] = g;
      rgba[p + 3] = 255;
    }
    ctx.putImageData(imgData, 0, 0);
  }

  function renderLogText() {
    const q = logFilter.value.trim().toLowerCase();
    const filtered = q
      ? logLines.filter((l) => l.toLowerCase().includes(q))
      : logLines;
    logCode.textContent = filtered.join('\n');
    logPre.scrollTop = logPre.scrollHeight;
  }

  function setConnStatus(mode, text) {
    connPill.classList.remove('is-live', 'is-down');
    if (mode === 'live') connPill.classList.add('is-live');
    if (mode === 'down') connPill.classList.add('is-down');
    connText.textContent = text;
  }

  function connectWs() {
    const proto = location.protocol === 'https:' ? 'wss:' : 'ws:';
    const url = `${proto}//${location.host}/ws`;
    setConnStatus('wait', 'Đang kết nối…');
    ws = new WebSocket(url);
    ws.binaryType = 'arraybuffer';

    ws.addEventListener('open', () => {
      reconnectDelay = 500;
      setConnStatus('live', 'Đang chạy');
      sendCmd({ t: 'refresh' });
    });

    ws.addEventListener('message', (ev) => {
      if (typeof ev.data === 'string') {
        try {
          const msg = JSON.parse(ev.data);
          if (msg.t === 'state' && msg.data) {
            applyStateToUi(msg.data);
          } else if (msg.t === 'log' && msg.line) {
            logLines.push(msg.line);
            if (logLines.length > 350) logLines.shift();
            if (logDialog.open) renderLogText();
          }
        } catch {}
        return;
      }

      const bytes = new Uint8Array(ev.data);
      if (bytes.length < 2) return;
      const type = bytes[0];
      if (type === MSG_FRAME_GRAY8_ZLIB) {
        frameQueue = frameQueue.then(() => renderFramePacket(bytes)).catch(() => {});
      } else if (type === MSG_AUDIO_PCM16 && bytes.length > 5) {
        const dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
        const sampleRate = dv.getUint32(1, false);
        enqueuePcm16(sampleRate, bytes.subarray(5));
      }
    });

    ws.addEventListener('close', () => {
      setConnStatus('down', 'Mất kết nối');
      setTimeout(connectWs, reconnectDelay);
      reconnectDelay = Math.min(3500, Math.round(reconnectDelay * 1.5));
    });

    ws.addEventListener('error', () => {
      ws.close();
    });
  }

  /* ---- Touch / Pointer mapping on E-Ink Canvas ---- */
  function mapPointerToEpd(e) {
    const rect = canvas.getBoundingClientRect();
    const nx = (e.clientX - rect.left) / Math.max(1, rect.width);
    const ny = (e.clientY - rect.top) / Math.max(1, rect.height);
    const x = Math.max(0, Math.min(canvas.width - 1, Math.round(nx * (canvas.width - 1))));
    const y = Math.max(0, Math.min(canvas.height - 1, Math.round(ny * (canvas.height - 1))));
    return { x, y, relX: e.clientX - rect.left, relY: e.clientY - rect.top };
  }

  function showRipple(relX, relY) {
    touchRipple.style.left = `${relX + 5}px`;
    touchRipple.style.top = `${relY + 5}px`;
    touchRipple.classList.add('is-active');
    clearTimeout(showRipple._t);
    showRipple._t = setTimeout(() => touchRipple.classList.remove('is-active'), 180);
  }

  canvas.addEventListener('pointerdown', (e) => {
    if (e.button !== undefined && e.button !== 0 && e.pointerType === 'mouse') return;
    e.preventDefault();
    ensureAudioUnlocked();
    activePointerId = e.pointerId;
    try { canvas.setPointerCapture(e.pointerId); } catch {}
    const pt = mapPointerToEpd(e);
    showRipple(pt.relX, pt.relY);
    sendCmd({ t: 'touch', down: true, x: pt.x, y: pt.y });
  });

  canvas.addEventListener('pointermove', (e) => {
    if (activePointerId !== e.pointerId) return;
    const now = performance.now();
    if (now - lastTouchMoveMs < 16) return;
    lastTouchMoveMs = now;
    const pt = mapPointerToEpd(e);
    sendCmd({ t: 'touch', down: true, x: pt.x, y: pt.y });
  });

  const endTouch = (e) => {
    if (activePointerId !== e.pointerId) return;
    activePointerId = null;
    try { canvas.releasePointerCapture(e.pointerId); } catch {}
    const pt = mapPointerToEpd(e);
    sendCmd({ t: 'touch', down: false, x: pt.x, y: pt.y });
  };
  canvas.addEventListener('pointerup', endTouch);
  canvas.addEventListener('pointercancel', endTouch);

  /* ---- Hardware Buttons (Dock + Side Keys) ---- */
  for (const el of document.querySelectorAll('[data-key]')) {
    const key = el.dataset.key;
    let pointerId = null;

    el.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      ensureAudioUnlocked();
      pointerId = e.pointerId;
      try { el.setPointerCapture(e.pointerId); } catch {}
      el.classList.add('is-pressed');
      sendCmd({ t: 'key', btn: key, down: true });
    });

    const release = (e) => {
      if (pointerId !== e.pointerId) return;
      pointerId = null;
      el.classList.remove('is-pressed');
      try { el.releasePointerCapture(e.pointerId); } catch {}
      sendCmd({ t: 'key', btn: key, down: false });
    };
    el.addEventListener('pointerup', release);
    el.addEventListener('pointercancel', release);
  }

  /* Desktop keyboard shortcuts */
  window.addEventListener('keydown', (e) => {
    if (toolsDialog.open || logDialog.open) return;
    if (e.target && ['INPUT', 'TEXTAREA'].includes(e.target.tagName)) return;
    const map = {
      ArrowLeft: 'prev',
      ArrowRight: 'next',
      ArrowUp: 'vol_up',
      ArrowDown: 'vol_down',
      h: 'home',
      H: 'home',
      a: 'ai',
      A: 'ai',
      p: 'power',
      P: 'power',
    };
    if (map[e.key]) {
      e.preventDefault();
      ensureAudioUnlocked();
      sendCmd({ t: 'key', btn: map[e.key] });
    } else if (e.key === 'r' || e.key === 'R') {
      sendCmd({ t: 'rotate' });
    } else if (e.key === 'f' || e.key === 'F') {
      sendCmd({ t: 'frontlight', toggle: true });
    }
  });

  /* ---- Topbar & Tools Controls ---- */
  btnAudio.addEventListener('click', () => {
    state.audioEnabled = !state.audioEnabled;
    localStorage.setItem('zn_audio', state.audioEnabled ? '1' : '0');
    if (state.audioEnabled) ensureAudioUnlocked();
    applyStateToUi(null);
  });

  btnWifi.addEventListener('click', () => {
    sendCmd({ t: 'wifi', online: !state.wifiOnline });
  });

  btnScale.addEventListener('click', () => {
    state.realSize = !state.realSize;
    localStorage.setItem('zn_real_size', state.realSize ? '1' : '0');
    applyScaleCss();
  });

  async function refreshBookListAndInfo() {
    try {
      const [booksRes, healthRes] = await Promise.all([
        fetch('/api/books'),
        fetch('/api/health'),
      ]);
      if (booksRes.ok) {
        const data = await booksRes.json();
        bookList.innerHTML = '';
        for (const item of data.books || []) {
          const li = document.createElement('li');
          li.textContent = `${item.name} (${(item.size / 1024).toFixed(1)} KB)`;
          bookList.appendChild(li);
        }
      }
      if (healthRes.ok) {
        const h = await healthRes.json();
        const parts = [];
        if (h.tunnelUrl) parts.push(`Tunnel: ${h.tunnelUrl}`);
        if (h.lanUrls?.length) parts.push(`LAN: ${h.lanUrls.join(' · ')}`);
        netUrls.textContent = parts.join(' | ');
      }
    } catch {}
  }

  btnTools.addEventListener('click', () => {
    toolsDialog.showModal();
    refreshBookListAndInfo();
  });

  btnLogs.addEventListener('click', () => {
    renderLogText();
    logDialog.showModal();
  });

  logFilter.addEventListener('input', renderLogText);
  document.getElementById('btn-log-clear').addEventListener('click', () => {
    logLines.length = 0;
    renderLogText();
  });

  chkRealSize.addEventListener('change', () => {
    state.realSize = chkRealSize.checked;
    localStorage.setItem('zn_real_size', state.realSize ? '1' : '0');
    applyScaleCss();
  });

  rngPhoneDiag.addEventListener('input', () => {
    state.phoneDiagIn = Number(rngPhoneDiag.value);
    localStorage.setItem('zn_phone_diag', String(state.phoneDiagIn));
    applyScaleCss();
  });

  document.getElementById('btn-rotate').addEventListener('click', () => sendCmd({ t: 'rotate' }));
  document.getElementById('btn-refresh').addEventListener('click', () => sendCmd({ t: 'refresh' }));
  document.getElementById('btn-ai-long').addEventListener('click', () => {
    toolsDialog.close();
    sendCmd({ t: 'key', btn: 'ai_long' });
  });
  document.getElementById('btn-pwr-long').addEventListener('click', () => {
    toolsDialog.close();
    sendCmd({ t: 'key', btn: 'power_long' });
  });

  chkWifi.addEventListener('change', () => sendCmd({ t: 'wifi', online: chkWifi.checked }));
  chkFl.addEventListener('change', () => {
    const b = Number(rngFlBright.value) || 50;
    if (chkFl.checked) {
      sendCmd({ t: 'frontlight', brightness: b, warmth: Number(rngFlWarm.value) });
    } else {
      sendCmd({ t: 'frontlight', toggle: true });
    }
  });
  rngFlBright.addEventListener('change', () => {
    sendCmd({ t: 'frontlight', brightness: Number(rngFlBright.value), warmth: Number(rngFlWarm.value) });
  });
  rngFlWarm.addEventListener('change', () => {
    sendCmd({ t: 'frontlight', brightness: Number(rngFlBright.value), warmth: Number(rngFlWarm.value) });
  });

  chkSharp.addEventListener('change', () => sendCmd({ t: 'eink', sharpness: chkSharp.checked }));
  chkGhost.addEventListener('change', () => sendCmd({ t: 'eink', ghosting: chkGhost.checked }));
  chkWave.addEventListener('change', () => sendCmd({ t: 'eink', waveform: chkWave.checked }));

  btnUploadGo.addEventListener('click', async () => {
    const f = fileUpload.files && fileUpload.files[0];
    if (!f) {
      uploadStatus.textContent = 'Hãy chọn một tệp sách hoặc font trước.';
      return;
    }
    uploadStatus.textContent = `Đang tải lên ${f.name}…`;
    try {
      const res = await fetch(`/api/upload?name=${encodeURIComponent(f.name)}`, {
        method: 'POST',
        body: await f.arrayBuffer(),
      });
      const data = await res.json();
      if (!res.ok) {
        uploadStatus.textContent = `Lỗi: ${data.error || res.status}`;
        return;
      }
      uploadStatus.textContent = `Đã lưu vào ${data.dest} (${(data.size / 1024).toFixed(1)} KB)`;
      fileUpload.value = '';
      refreshBookListAndInfo();
    } catch (err) {
      uploadStatus.textContent = `Lỗi tải lên: ${err.message}`;
    }
  });

  document.getElementById('btn-restart-sim').addEventListener('click', async () => {
    await fetch('/api/reset-sim', { method: 'POST' });
    toolsDialog.close();
  });

  document.getElementById('btn-wipe-nvs').addEventListener('click', async () => {
    await fetch('/api/reset-sim?wipeNvs=1', { method: 'POST' });
    toolsDialog.close();
  });

  window.addEventListener('resize', applyScaleCss);
  document.addEventListener('visibilitychange', () => {
    if (!document.hidden) sendCmd({ t: 'refresh' });
  });

  if ('serviceWorker' in navigator) {
    navigator.serviceWorker.register('/sw.js').catch(() => {});
  }

  applyScaleCss();
  applyStateToUi(null);
  connectWs();
})();
