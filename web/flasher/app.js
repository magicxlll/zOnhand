import { ESPLoader, Transport } from "./esptool-bundle.js";

const FLASHER_VERSION = "v0.0.12";
const FLASH_16MB_BYTES = 16 * 1024 * 1024;
const OTA_0_MAX_BYTES = 5 * 1024 * 1024;
const NVS_256K_OFFSET = 0xfb0000;
const NVS_256K_SIZE = 0x40000;
const OTADATA_OFFSET = 0xd000;
const OTADATA_SIZE = 0x2000;
const APP_DEFAULT_OFFSET = 0x10000;

const DEFAULT_MANIFEST = {
  version: "0.0.12",
  debug_build: "zOnhand v0.0.12",
  notes: "zOnhand OS · Metalio E-Ink 4.7 Plus (ESP32-S31 · 256 KiB NVS @ 0xFB0000).",
  artifacts: {
    app: { file: "zOnhand_metalio47_firmware.bin", path: "./releases/zOnhand_metalio47_firmware.bin", offset: "0x10000", size: 0, sha256: "" },
    full: { file: "zOnhand_metalio47_full.bin", path: "./releases/zOnhand_metalio47_full.bin", offset: "0x0", size: 0, sha256: "" },
    bootloader: { file: "bootloader.bin", path: "./releases/bootloader.bin", offset: "0x2000", size: 0, sha256: "" },
    partitions: { file: "partitions.bin", path: "./releases/partitions.bin", offset: "0x8000", size: 0, sha256: "" },
    ota_data_initial: { file: "ota_data_initial.bin", path: "./releases/ota_data_initial.bin", offset: "0xD000", size: 0, sha256: "" }
  }
};

// DOM references
const themeToggleBtn = document.getElementById("theme-toggle-btn");
const themeToggleLabel = document.getElementById("theme-toggle-label");
const browserStatusPill = document.getElementById("browser-status-pill");
const browserStatusText = document.getElementById("browser-status-text");
const browserWarningBanner = document.getElementById("browser-warning-banner");

const manifestVersionBadge = document.getElementById("manifest-version-badge");
const zeroUsbFilename = document.getElementById("zero-usb-filename");
const zeroUsbSizeVer = document.getElementById("zero-usb-size-ver");
const zeroUsbNotes = document.getElementById("zero-usb-notes");
const manifestShaEl = document.getElementById("manifest-sha256");
const copyShaBtn = document.getElementById("copy-sha-btn");
const zeroUsbDownloadBtn = document.getElementById("zero-usb-download-btn");
const releaseAvailabilityHint = document.getElementById("release-availability-hint");

const deviceStage = document.getElementById("device-stage");
const svgScreenTitle = document.getElementById("svg-screen-title");
const svgScreenSub = document.getElementById("svg-screen-sub");
const svgProgFill = document.getElementById("svg-prog-fill");
const connStateText = document.getElementById("conn-state-text");
const chipNameEl = document.getElementById("chip-name");
const macAddrEl = document.getElementById("mac-address");
const connModeText = document.getElementById("conn-mode-text");
const partitionStatusText = document.getElementById("partition-status-text");
const partitionDetailBox = document.getElementById("partition-detail-box");
const partitionGuidanceLine = document.getElementById("partition-guidance-line");
const step2LockBadge = document.getElementById("step2-lock-badge");

const baudRateSelect = document.getElementById("baud-rate");
const connectBtn = document.getElementById("connect-btn");
const disconnectBtn = document.getElementById("disconnect-btn");
const backupBtn = document.getElementById("backup-btn");
const rollbackOta0Btn = document.getElementById("rollback-ota0-btn");
const backupVerifiedPill = document.getElementById("backup-verified-pill");
const restoreFileInput = document.getElementById("restore-file-input");
const restoreBtn = document.getElementById("restore-btn");

const modeCards = document.querySelectorAll(".mode-card");
const cardModeApp = document.getElementById("card-mode-app");
const cardModeFull = document.getElementById("card-mode-full");
const cardModeCustom = document.getElementById("card-mode-custom");
const radioApp = document.getElementById("mode-app");
const radioFull = document.getElementById("mode-full");
const radioCustom = document.getElementById("mode-custom");
const fullSuboptions = document.getElementById("full-suboptions");
const fullVariantSplit = document.getElementById("full-variant-split");
const customFileContainer = document.getElementById("custom-file-container");
const customFileInput = document.getElementById("custom-file");
const customOffsetInput = document.getElementById("custom-offset");
const customClearOtaCheckbox = document.getElementById("custom-clear-ota");

const shaVerifyBox = document.getElementById("sha-verify-box");
const shaVerifyState = document.getElementById("sha-verify-state");
const shaVerifyDetail = document.getElementById("sha-verify-detail");
const autoBackupBeforeFlash = document.getElementById("auto-backup-before-flash");
const riskConfirmCheckbox = document.getElementById("risk-confirm-checkbox");
const flashBtn = document.getElementById("flash-btn");

const progressLabel = document.getElementById("progress-label");
const progressPercent = document.getElementById("progress-percent");
const progressBarFill = document.getElementById("progress-bar-fill");
const progressBytes = document.getElementById("progress-bytes");
const progressSpeed = document.getElementById("progress-speed");
const progressStatus = document.getElementById("progress-status");

const bootMonitorBtn = document.getElementById("boot-monitor-btn");
const bootMonitorStopBtn = document.getElementById("boot-monitor-stop-btn");
const bootMonitorStatus = document.getElementById("boot-monitor-status");
const bootMonitorStatusText = document.getElementById("boot-monitor-status-text");
const downloadDiagBtn = document.getElementById("download-diag-btn");

const terminalEl = document.getElementById("terminal");
const copyTerminalBtn = document.getElementById("copy-terminal-btn");
const clearTerminalBtn = document.getElementById("clear-terminal-btn");

const macDrawer = document.getElementById("mac-drawer");
const drawerBackdrop = document.getElementById("drawer-backdrop");
const openMacDrawerBtn = document.getElementById("open-mac-drawer-btn");
const inlineMacHelpBtn = document.getElementById("inline-mac-help-btn");
const footerMacDrawerBtn = document.getElementById("footer-mac-drawer-btn");
const closeMacDrawerBtn = document.getElementById("close-mac-drawer-btn");
const copyDiagCmdBtn = document.getElementById("copy-diag-cmd-btn");
const diagCmdText = document.getElementById("diag-cmd-text");

// Runtime state
let device = null;
let transport = null;
let esploader = null;
let isBusy = false;
let hasSessionBackup = false;
let detectedPartitionLayout = "unscanned"; // new | rc | legacy | blank | unknown | unreadable | unscanned
let decodedPartitions = [];
let manifestData = structuredClone(DEFAULT_MANIFEST);

// Boot monitor & diagnostic report state
let bootMonitorPort = null;
let bootMonitorReader = null;
let bootMonitorPipeClosed = null;
let bootMonitorActive = false;
let bootMonitorStopping = false;
let bootMonitorHealth = "idle"; // idle | listening | ready | panic
let bootMonitorLog = [];
const flasherActionLog = [];

let lastDeviceTelemetry = {
  chipName: "Chưa kết nối",
  mac: "—",
  connMode: "—",
  layout: "unscanned",
  partitions: [],
  scannedAt: null
};

function nowStamp() {
  const d = new Date();
  const pad = (n, w = 2) => String(n).padStart(w, "0");
  return `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}.${pad(d.getMilliseconds(), 3)}`;
}

function recordFlasherLine(line) {
  flasherActionLog.push(`[${nowStamp()}] ${line}`);
  if (flasherActionLog.length > 2000) flasherActionLog.shift();
}

const terminal = {
  clean() {
    terminalEl.textContent = "";
    recordFlasherLine("[CONSOLE CLEARED]");
  },
  writeLine(line) {
    recordFlasherLine(line);
    terminalEl.textContent += `${line}\n`;
    terminalEl.scrollTop = terminalEl.scrollHeight;
  },
  write(chunk) {
    terminalEl.textContent += chunk;
    terminalEl.scrollTop = terminalEl.scrollHeight;
  }
};

function sleepMs(ms) {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

function formatBytesMB(bytes) {
  return (bytes / (1024 * 1024)).toFixed(2);
}

function formatSizeKiB(bytes) {
  if (bytes >= 1024 * 1024 && bytes % (1024 * 1024) === 0) {
    return `${bytes / (1024 * 1024)} MiB`;
  }
  if (bytes >= 1024) {
    return `${Math.round(bytes / 1024)} KiB`;
  }
  return `${bytes} B`;
}

function formatEta(seconds) {
  if (!Number.isFinite(seconds) || seconds < 0) return "—";
  const rounded = Math.ceil(seconds);
  if (rounded < 60) return `${rounded}s`;
  return `${Math.floor(rounded / 60)}m${String(rounded % 60).padStart(2, "0")}s`;
}

function setDeviceVisualState(state, title, sub, stateLabel, stateClass) {
  deviceStage.setAttribute("data-state", state);
  svgScreenTitle.textContent = title;
  svgScreenSub.textContent = sub;
  connStateText.textContent = stateLabel;
  connStateText.className = `t-val ${stateClass}`;
}

function updateProgress(written, total, startTimeMs, labelText) {
  const safeTotal = Math.max(1, total);
  const pct = Math.min(100, Math.floor((written / safeTotal) * 100));
  const elapsedSec = Math.max(0.05, (Date.now() - startTimeMs) / 1000);
  const bytesPerSec = written / elapsedSec;
  progressLabel.textContent = labelText;
  progressPercent.textContent = `${pct}%`;
  progressBarFill.classList.remove("is-done", "is-error");
  progressBarFill.style.width = `${pct}%`;
  svgProgFill.setAttribute("width", String(Math.round((80 * pct) / 100)));
  progressBytes.textContent = `${formatBytesMB(written)} / ${formatBytesMB(safeTotal)} MB`;
  progressSpeed.textContent = `${(bytesPerSec / 1024).toFixed(1)} KB/s · ETA ${formatEta(bytesPerSec > 0 ? (safeTotal - written) / bytesPerSec : -1)}`;
}

function setProgressComplete(labelText, statusText) {
  progressLabel.textContent = labelText;
  progressPercent.textContent = "100%";
  progressBarFill.style.width = "100%";
  progressBarFill.classList.remove("is-error");
  progressBarFill.classList.add("is-done");
  svgProgFill.setAttribute("width", "80");
  progressStatus.textContent = statusText;
}

function setProgressError(labelText, statusText) {
  progressLabel.textContent = labelText;
  progressBarFill.classList.remove("is-done");
  progressBarFill.classList.add("is-error");
  progressStatus.textContent = statusText;
}

// ============================================================================
// Theme & Drawer
// ============================================================================

function applyTheme(theme) {
  const normalized = theme === "light" ? "light" : "dark";
  document.documentElement.setAttribute("data-theme", normalized);
  themeToggleLabel.textContent = normalized === "dark" ? "Giấy Báo Sáng" : "Mực Đêm Tối";
  try { localStorage.setItem("zonhand_flasher_theme", normalized); } catch (_) {}
}

applyTheme((() => {
  try { return localStorage.getItem("zonhand_flasher_theme") || "dark"; } catch (_) { return "dark"; }
})());

themeToggleBtn.addEventListener("click", () => {
  applyTheme(document.documentElement.getAttribute("data-theme") === "dark" ? "light" : "dark");
});

function openMacDrawer() {
  macDrawer.hidden = false;
  drawerBackdrop.hidden = false;
  closeMacDrawerBtn.focus();
}

function closeMacDrawer() {
  macDrawer.hidden = true;
  drawerBackdrop.hidden = true;
}

openMacDrawerBtn.addEventListener("click", openMacDrawer);
inlineMacHelpBtn.addEventListener("click", openMacDrawer);
footerMacDrawerBtn.addEventListener("click", openMacDrawer);
closeMacDrawerBtn.addEventListener("click", closeMacDrawer);
drawerBackdrop.addEventListener("click", closeMacDrawer);
document.addEventListener("keydown", (event) => {
  if (event.key === "Escape" && !macDrawer.hidden) closeMacDrawer();
});

copyDiagCmdBtn.addEventListener("click", async () => {
  try {
    await navigator.clipboard.writeText(diagCmdText.textContent.trim());
    copyDiagCmdBtn.textContent = "Đã chép";
    setTimeout(() => { copyDiagCmdBtn.textContent = "Sao chép"; }, 1600);
  } catch (_) {}
});

// ============================================================================
// Web Serial Check & Manifest
// ============================================================================

if ("serial" in navigator) {
  browserStatusPill.className = "status-pill status-ok";
  browserStatusText.textContent = "Web Serial sẵn sàng";
} else {
  browserStatusPill.className = "status-pill status-error";
  browserStatusText.textContent = "Trình duyệt chưa hỗ trợ Web Serial";
  browserWarningBanner.style.display = "flex";
  connectBtn.disabled = true;
  bootMonitorBtn.disabled = true;
}

function normalizeManifest(raw) {
  if (!raw || typeof raw !== "object") return structuredClone(DEFAULT_MANIFEST);
  if (raw.artifacts && typeof raw.artifacts === "object") {
    return {
      ...DEFAULT_MANIFEST,
      ...raw,
      artifacts: { ...DEFAULT_MANIFEST.artifacts, ...raw.artifacts }
    };
  }
  const appFile = raw.file || "zOnhand_metalio47_firmware.bin";
  return {
    ...DEFAULT_MANIFEST,
    version: raw.version || DEFAULT_MANIFEST.version,
    notes: raw.notes || DEFAULT_MANIFEST.notes,
    artifacts: {
      ...DEFAULT_MANIFEST.artifacts,
      app: {
        file: appFile,
        path: `./releases/${appFile}`,
        offset: "0x10000",
        size: Number(raw.size) || 0,
        sha256: typeof raw.sha256 === "string" ? raw.sha256.trim().toLowerCase() : ""
      }
    }
  };
}

async function checkArtifactExists(url) {
  try {
    const res = await fetch(url, { method: "HEAD", cache: "no-store" });
    return res.ok;
  } catch (_) {
    return false;
  }
}

async function loadManifest() {
  const candidates = ["./releases/manifest.json", "./manifest.json"];
  let loaded = null;
  let sourceUrl = "./manifest.json";
  for (const url of candidates) {
    try {
      const res = await fetch(`${url}?t=${Date.now()}`, { cache: "no-store" });
      if (res.ok) { loaded = await res.json(); sourceUrl = url; break; }
    } catch (_) {}
  }

  manifestData = normalizeManifest(loaded);
  const appArt = manifestData.artifacts.app;
  const appPath = appArt.path || `./releases/${appArt.file}`;
  const verLabel = manifestData.debug_build || `v${manifestData.version}`;
  const sizeLabel = appArt.size > 0 ? `${formatBytesMB(appArt.size)} MB (${appArt.size.toLocaleString()} B)` : "< 5 MiB";

  manifestVersionBadge.textContent = verLabel;
  zeroUsbFilename.textContent = appArt.file;
  zeroUsbSizeVer.textContent = `${verLabel} · ${sizeLabel}`;
  zeroUsbNotes.textContent = manifestData.notes || "Bản phát hành zOnhand OS.";
  zeroUsbDownloadBtn.href = appPath;
  zeroUsbDownloadBtn.setAttribute("download", appArt.file);
  manifestShaEl.textContent = appArt.sha256 && /^[a-f0-9]{64}$/i.test(appArt.sha256)
    ? appArt.sha256.toLowerCase()
    : "Chưa có mã băm cố định.";

  const available = await checkArtifactExists(appPath);
  releaseAvailabilityHint.textContent = available
    ? `Nguồn ${sourceUrl} · Sẵn sàng tải xuống trực tiếp.`
    : `Đặt file phát hành vào web/flasher/releases/ để bật tải trực tiếp.`;
}

loadManifest();

copyShaBtn.addEventListener("click", async () => {
  const sha = manifestData.artifacts?.app?.sha256 || manifestShaEl.textContent;
  try {
    await navigator.clipboard.writeText(sha);
    copyShaBtn.textContent = "Đã sao chép";
    setTimeout(() => { copyShaBtn.textContent = "Sao chép SHA-256"; }, 1600);
  } catch (_) {}
});

// ============================================================================
// Partition Table Scanner (0x8000 · 256 KiB NVS @ 0xFB0000 aligned)
// ============================================================================

function parseS31Partitions(raw) {
  const data = new Uint8Array(raw);
  if (data.length !== 0x1000) return { layout: "unreadable", entries: [] };
  if (data.every((v) => v === 0xff)) return { layout: "blank", entries: [] };

  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  const found = new Map();
  const entries = [];
  let invalidEntry = false;

  for (let off = 0; off + 32 <= data.length && view.getUint16(off, true) === 0x50aa; off += 32) {
    const type = data[off + 2];
    const subtype = data[off + 3];
    const offset = view.getUint32(off + 4, true);
    const size = view.getUint32(off + 8, true);
    const name = String.fromCharCode(...data.subarray(off + 12, off + 28)).split("\0")[0];
    const flags = view.getUint32(off + 28, true);
    entries.push({ name, type, subtype, offset, size, flags });
    if (found.has(name) || flags !== 0) {
      invalidEntry = true;
    } else {
      found.set(name, [type, subtype, offset, size].join(","));
    }
  }

  if (invalidEntry || entries.length === 0) {
    return { layout: "unknown", entries };
  }

  const common = {
    otadata: [1, 0, 0xd000, 0x2000],
    phy_init: [1, 1, 0xf000, 0x1000],
    ota_0: [0, 16, 0x10000, 0x500000],
    ota_1: [0, 17, 0x510000, 0x500000],
    coredump: [1, 3, 0xff0000, 0x10000]
  };
  if (Object.entries(common).some(([name, shape]) => found.get(name) !== shape.join(","))) {
    return { layout: "unknown", entries };
  }

  const legacyNvs = [1, 2, 0x9000, 0x4000].join(",");
  if (found.size === 7 && found.get("nvs") === legacyNvs && found.get("storage") === [1, 129, 0xa10000, 0x5e0000].join(",")) {
    return { layout: "legacy", entries };
  }
  if (found.get("nvs") === [1, 2, 0xfb0000, 0x40000].join(",") && found.get("storage") === [1, 129, 0xa10000, 0x5a0000].join(",")) {
    if (found.size === 7) return { layout: "new", entries };
    if (found.size === 8 && found.get("nvs_old") === legacyNvs) return { layout: "rc", entries };
  }
  return { layout: "unknown", entries };
}

function escapeHtml(text) {
  return String(text)
    .replaceAll("&", "&amp;")
    .replaceAll("<", "&lt;")
    .replaceAll(">", "&gt;");
}

function renderPartitionDetailBox(layout, entries) {
  if (!partitionDetailBox) return;
  const header = `
    <div class="partition-detail-head">
      <span>BẢNG PHÂN VÙNG 0x8000 GIẢI MÃ</span>
      <span class="mono-val">${entries.length > 0 ? `${entries.length} phân vùng` : "16 MB Flash"}</span>
    </div>
  `;

  if (layout === "unscanned") {
    partitionDetailBox.innerHTML = `${header}<div class="partition-detail-empty">Kết nối thiết bị để đọc danh sách phân vùng (otadata, ota_0, ota_1, storage, nvs...).</div>`;
    return;
  }
  if (layout === "unreadable") {
    partitionDetailBox.innerHTML = `${header}<div class="partition-detail-empty">Chế độ <code>--no-stub</code> không đọc được bảng phân vùng 0x8000. Hãy dùng Stub 460,800 để soi chi tiết.</div>`;
    return;
  }
  if (layout === "blank" || entries.length === 0) {
    partitionDetailBox.innerHTML = `${header}<div class="partition-detail-empty">Flash 0x8000 trống hoặc chưa có bảng phân vùng ESP-IDF hợp lệ.</div>`;
    return;
  }

  const chips = entries.map((e) => {
    const highlight = e.name === "nvs" || e.name === "otadata" || e.name === "ota_0" || e.name === "ota_1" || e.name === "storage";
    const hexAddr = `0x${e.offset.toString(16).toUpperCase()}`;
    return `
      <div class="partition-chip ${highlight ? "is-highlight" : ""}">
        <span class="partition-chip-name">${escapeHtml(e.name)}</span>
        <span class="partition-chip-meta">@ ${hexAddr} (${formatSizeKiB(e.size)})</span>
      </div>
    `;
  }).join("");

  partitionDetailBox.innerHTML = `${header}<div class="partition-grid">${chips}</div>`;
}

function applyPartitionGuidance(layout, entries = []) {
  detectedPartitionLayout = layout;
  decodedPartitions = entries;
  renderPartitionDetailBox(layout, entries);

  const connected = Boolean(esploader);
  const appAllowed = connected && layout === "new";

  radioApp.disabled = !appAllowed;
  radioFull.disabled = !connected;
  radioCustom.disabled = !connected;

  cardModeApp.classList.toggle("is-disabled", !appAllowed);
  cardModeFull.classList.toggle("is-disabled", !connected);
  cardModeCustom.classList.toggle("is-disabled", !connected);

  if (!connected || layout === "unscanned") {
    partitionStatusText.textContent = "Chờ đọc khi kết nối...";
    partitionGuidanceLine.innerHTML = "Sau khi kết nối ở Bước 1, hệ thống tự quét <code>0x8000</code> để mở khóa và đề xuất chế độ an toàn nhất.";
    step2LockBadge.textContent = "Chờ kết nối Bước 1";
    step2LockBadge.className = "badge badge-muted";
    radioApp.checked = true;
  } else if (layout === "new") {
    partitionStatusText.textContent = "256 KiB NVS @ 0xFB0000 ✓ (Tương thích 100%)";
    partitionGuidanceLine.innerHTML = "<strong>100% tương thích zOnhand v0.0.7 &amp; dpReader &gt;= 1.4.2–1.8.9-vn:</strong> hệ thống tự chọn <strong>Cập Nhật Ứng Dụng</strong> để giữ nguyên sách <code>/flash</code>, Wi-Fi, VCOM &amp; bảo toàn <code>dpReader</code> ở <code>ota_1</code>.";
    step2LockBadge.textContent = "Đã mở khóa · Đề xuất: Cập Nhật Ứng Dụng";
    step2LockBadge.className = "badge badge-emerald";
    radioApp.checked = true;
  } else if (layout === "legacy") {
    partitionStatusText.textContent = "Layout cũ 16 KiB NVS @ 0x9000 — Cần Nạp Toàn Phần";
    partitionGuidanceLine.innerHTML = "Phát hiện layout <strong>16 KiB NVS cũ (dpReader &lt;= 1.4.1)</strong>: tự khóa Cập Nhật Ứng Dụng và chọn <strong>Nạp Toàn Phần 0x0</strong> để nâng lên chuẩn <code>256 KiB NVS @ 0xFB0000</code> mới.";
    step2LockBadge.textContent = "Đã mở khóa · Đề xuất: Nạp Toàn Phần 0x0";
    step2LockBadge.className = "badge badge-amber";
    radioFull.checked = true;
  } else if (layout === "rc") {
    partitionStatusText.textContent = "Layout chuyển tiếp (rc) — Đề xuất Nạp Toàn Phần";
    partitionGuidanceLine.innerHTML = "Phát hiện phân vùng chuyển tiếp (<code>rc</code>): tự chọn <strong>Nạp Toàn Phần 0x0</strong> để chuẩn hóa hoàn toàn về <code>256 KiB NVS @ 0xFB0000</code>.";
    step2LockBadge.textContent = "Đã mở khóa · Đề xuất: Nạp Toàn Phần 0x0";
    step2LockBadge.className = "badge badge-amber";
    radioFull.checked = true;
  } else if (layout === "blank") {
    partitionStatusText.textContent = "Flash trống — Cần Nạp Toàn Phần";
    partitionGuidanceLine.innerHTML = "Flash chưa có bảng phân vùng: tự chọn <strong>Nạp Toàn Phần 0x0</strong>.";
    step2LockBadge.textContent = "Đã mở khóa · Đề xuất: Nạp Toàn Phần 0x0";
    step2LockBadge.className = "badge badge-amber";
    radioFull.checked = true;
  } else if (layout === "unknown") {
    partitionStatusText.textContent = "CloudZao gốc / Layout lạ — Cần Nạp Toàn Phần";
    partitionGuidanceLine.innerHTML = "Phân vùng chưa theo chuẩn 256 KiB NVS: tự chọn <strong>Nạp Toàn Phần 0x0</strong> (nên bật tự động sao lưu 16 MB trước khi nạp).";
    step2LockBadge.textContent = "Đã mở khóa · Đề xuất: Nạp Toàn Phần 0x0";
    step2LockBadge.className = "badge badge-amber";
    radioFull.checked = true;
  } else if (layout === "unreadable") {
    partitionStatusText.textContent = "Chưa đọc được 0x8000 (--no-stub)";
    partitionGuidanceLine.innerHTML = "Không đọc bảng phân vùng qua <code>--no-stub</code>. Khuyên dùng kết nối Stub (460,800) để tự kiểm <code>0x8000</code> hoặc chọn <strong>Nạp Toàn Phần 0x0</strong>.";
    step2LockBadge.textContent = "Đã mở khóa · --no-stub (Nạp Toàn Phần)";
    step2LockBadge.className = "badge badge-amber";
    radioFull.checked = true;
  }

  syncModeCardsUI();
  updateFlashReadiness();
}

// ============================================================================
// Risk Gate & Mode Selection
// ============================================================================

function resetRiskAgreement() {
  riskConfirmCheckbox.checked = false;
  updateFlashReadiness();
}

function updateFlashReadiness() {
  const connected = Boolean(esploader);
  const ready = connected && !isBusy && riskConfirmCheckbox.checked;
  flashBtn.disabled = !ready;
}

function syncModeCardsUI() {
  modeCards.forEach((card) => {
    const input = card.querySelector('input[type="radio"][name="flash-mode"]');
    card.classList.toggle("active", Boolean(input && input.checked));
  });
  fullSuboptions.style.display = radioFull.checked ? "flex" : "none";
  customFileContainer.style.display = radioCustom.checked ? "flex" : "none";
}

modeCards.forEach((card) => {
  card.addEventListener("click", () => {
    if (isBusy) return;
    const input = card.querySelector('input[type="radio"][name="flash-mode"]');
    if (input && !input.disabled) {
      input.checked = true;
      syncModeCardsUI();
      resetRiskAgreement();
    }
  });
});

riskConfirmCheckbox.addEventListener("change", updateFlashReadiness);
customFileInput.addEventListener("change", resetRiskAgreement);
clearTerminalBtn.addEventListener("click", () => terminal.clean());
copyTerminalBtn.addEventListener("click", async () => {
  try {
    await navigator.clipboard.writeText(terminalEl.textContent);
    copyTerminalBtn.textContent = "Đã chép";
    setTimeout(() => { copyTerminalBtn.textContent = "Sao chép log"; }, 1600);
  } catch (_) {}
});
restoreFileInput.addEventListener("change", () => {
  restoreBtn.disabled = !esploader || isBusy || !restoreFileInput.files?.length;
});

// ============================================================================
// Connect / Partition Check / Disconnect
// ============================================================================

function parseConnectionSelection() {
  const val = baudRateSelect.value;
  if (val === "115200-nostub") return { baudrate: 115200, noStub: true };
  return { baudrate: parseInt(val, 10) || 115200, noStub: false };
}

function describePartitionLayout(layout) {
  switch (layout) {
    case "new":
      return "256 KiB NVS @ 0xFB0000 (tương thích 100% zOnhand v0.0.7+ & dpReader >= 1.4.2–1.8.9-vn)";
    case "legacy":
      return "16 KiB NVS cũ @ 0x9000 (dpReader <= 1.4.1) — cần Nạp Toàn Phần lên 256 KiB NVS";
    case "rc":
      return "Phân vùng chuyển tiếp (rc) — cần Nạp Toàn Phần chuẩn hóa 256 KiB NVS";
    case "blank":
      return "Flash trống — cần Nạp Toàn Phần";
    case "unknown":
      return "Máy gốc CloudZao hoặc phân vùng khác — cần Nạp Toàn Phần";
    default:
      return "Chế độ an toàn — Nạp Toàn Phần";
  }
}

function updateActionButtonsConnected(connected) {
  const serialOk = "serial" in navigator;
  connectBtn.style.display = connected ? "none" : "inline-flex";
  disconnectBtn.style.display = connected ? "inline-flex" : "none";
  connectBtn.disabled = !serialOk || isBusy;
  backupBtn.disabled = !connected || isBusy;
  rollbackOta0Btn.disabled = !connected || isBusy;
  restoreBtn.disabled = !connected || isBusy || !restoreFileInput.files?.length;
  baudRateSelect.disabled = connected || isBusy;
  bootMonitorBtn.disabled = !serialOk || isBusy || bootMonitorActive;
  bootMonitorStopBtn.disabled = !bootMonitorActive;
  updateFlashReadiness();
}

async function disconnectDevice(quiet = false) {
  try {
    if (transport) await transport.disconnect();
  } catch (err) {
    console.warn("Lỗi ngắt kết nối:", err);
  } finally {
    device = null;
    transport = null;
    esploader = null;
    isBusy = false;
    chipNameEl.textContent = "—";
    macAddrEl.textContent = "—";
    connModeText.textContent = "";
    applyPartitionGuidance("unscanned", []);
    setDeviceVisualState("disconnected", "CHỜ USB", "ESP32-S31", "Chưa kết nối", "state-idle");
    updateActionButtonsConnected(false);
    if (!quiet) terminal.writeLine("[*] Đã ngắt kết nối thiết bị.");
  }
}

async function connectAndIdentifyDevice({ baudrate, noStub }) {
  terminal.clean();
  resetRiskAgreement();
  terminal.writeLine("[*] Mở hộp thoại chọn cổng Web Serial...");

  // Must invoke requestPort() synchronously within user click gesture
  const selectedPort = await navigator.serial.requestPort({});

  if (bootMonitorActive) {
    await stopBootMonitor(true);
    await sleepMs(120);
  }

  device = selectedPort;
  setDeviceVisualState("busy", "ĐANG ĐỒNG BỘ", `${baudrate} baud`, "Đang đồng bộ...", "state-busy");
  progressLabel.textContent = "Đang kết nối Metalio 4.7 Plus...";
  progressStatus.textContent = "Đang đồng bộ cổng USB Serial/JTAG ESP32-S31...";

  transport = new Transport(device, true);
  esploader = new ESPLoader({ transport, baudrate, terminal, romBaudrate: 115200 });

  let chipName = "";
  if (noStub) {
    await esploader.detectChip("default_reset");
    if (!esploader.chip) throw new Error("Không nhận diện được chip qua ROM Bootloader.");
    chipName = esploader.chip.getChipDescription
      ? await esploader.chip.getChipDescription(esploader)
      : esploader.chip.CHIP_NAME;
  } else {
    chipName = await esploader.main();
  }

  const normalizedChip = String(chipName || esploader.chip?.CHIP_NAME || "").toUpperCase();
  terminal.writeLine(`[+] Chip phát hiện: ${chipName}`);
  if (!normalizedChip.includes("ESP32-S31")) {
    setDeviceVisualState("error", "SAI CHIP!", normalizedChip || "UNKNOWN", "Từ chối chip lạ", "state-err");
    await disconnectDevice(true);
    throw new Error(`Từ chối an toàn: Thiết bị "${chipName || "?"}" không phải ESP32-S31.`);
  }

  let mac = "Không xác định";
  try { mac = await esploader.chip.readMac(esploader); } catch (_) {}

  const connModeStr = esploader.IS_STUB ? `Stub · ${baudrate} baud` : "ROM --no-stub";
  chipNameEl.textContent = chipName || "ESP32-S31";
  macAddrEl.textContent = mac;
  connModeText.textContent = connModeStr;

  let layout = "unreadable";
  let entries = [];
  if (esploader.IS_STUB) {
    try {
      terminal.writeLine("[*] Đang đọc bảng phân vùng tại 0x8000...");
      const tbl = await esploader.readFlash(0x8000, 0x1000);
      const parsed = parseS31Partitions(tbl);
      layout = parsed.layout;
      entries = parsed.entries;
      terminal.writeLine(`[+] Phân vùng 0x8000: ${layout} (${entries.length} entries)`);
      for (const e of entries) {
        terminal.writeLine(`    - ${e.name.padEnd(10)} @ 0x${e.offset.toString(16).padStart(6, "0")} (${formatSizeKiB(e.size)})`);
      }
    } catch (e) {
      terminal.writeLine(`[!] Không đọc được 0x8000: ${e.message || e}`);
      layout = "unreadable";
    }
  }

  lastDeviceTelemetry = {
    chipName: chipName || "ESP32-S31",
    mac,
    connMode: connModeStr,
    layout,
    partitions: entries,
    scannedAt: new Date().toISOString()
  };

  applyPartitionGuidance(layout, entries);
  setDeviceVisualState("connected", "SẴN SÀNG", mac, "Đã kết nối ✓", "state-ok");
  updateActionButtonsConnected(true);
  progressStatus.textContent = `Đã kết nối ESP32-S31 (${describePartitionLayout(layout)}). Tiếp tục Bước 2 ở bên dưới.`;
  return { chipName, mac, layout, entries };
}

connectBtn.addEventListener("click", async () => {
  if (isBusy) return;
  try {
    const sel = parseConnectionSelection();
    await connectAndIdentifyDevice(sel);
  } catch (error) {
    const userCancelled = error?.name === "NotFoundError";
    terminal.writeLine(`[!] Lỗi kết nối: ${error.message || error}`);
    await disconnectDevice(true);
    if (!userCancelled) {
      alert(
        `Không thể kết nối Metalio 4.7 Plus: ${error.message || error}\n\n` +
        "Gợi ý:\n• Đưa máy về BOOT (Cài đặt → Nạp ROM hoặc giữ AI + Nguồn 3–5s).\n• Mac M4: dùng Hub USB-C → USB-A + cáp USB-A → USB-C."
      );
    } else {
      progressStatus.textContent = "Bạn đã đóng hộp thoại chọn cổng. Bấm 'Kết Nối Thiết Bị' và chọn COM5 (hoặc cu.usbmodem...).";
    }
  }
});

disconnectBtn.addEventListener("click", async () => {
  if (isBusy && !confirm("Đang đọc/ghi Flash. Bạn có chắc muốn ngắt kết nối không?")) return;
  await disconnectDevice();
});

// ============================================================================
// Verification Helpers & S31 RTS Reset
// ============================================================================

async function computeSha256Hex(data) {
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  const hashBuffer = await crypto.subtle.digest("SHA-256", bytes);
  return Array.from(new Uint8Array(hashBuffer)).map((b) => b.toString(16).padStart(2, "0")).join("");
}

function setVerifyBoxState(kind, badgeText, detailHtml) {
  shaVerifyBox.classList.remove("verify-ok", "verify-fail");
  if (kind === "ok") shaVerifyBox.classList.add("verify-ok");
  if (kind === "fail") shaVerifyBox.classList.add("verify-fail");
  shaVerifyState.textContent = badgeText;
  shaVerifyDetail.innerHTML = detailHtml;
}

async function verifyBufferWithManifest(label, buffer, expectedSha) {
  const actualSha = await computeSha256Hex(buffer);
  terminal.writeLine(`[SHA256] ${label}: ${actualSha}`);
  const cleanExpected = typeof expectedSha === "string" ? expectedSha.trim().toLowerCase() : "";
  if (/^[a-f0-9]{64}$/.test(cleanExpected)) {
    if (actualSha !== cleanExpected) {
      setVerifyBoxState("fail", "SAI LỆCH SHA-256!", `<strong>${label}</strong> không khớp manifest.`);
      throw new Error(`Kiểm chứng SHA-256 thất bại cho ${label}! Đã hủy ghi Flash.`);
    }
    setVerifyBoxState("ok", "Khớp SHA-256 ✓", `<strong>${label}</strong> khớp 100%: <code>${actualSha}</code>`);
  } else {
    setVerifyBoxState("ok", "Đã kiểm ảnh ✓", `<strong>${label}</strong> SHA-256: <code>${actualSha}</code>`);
  }
  return actualSha;
}

async function fetchReleaseBinary(path, fileLabel) {
  terminal.writeLine(`[*] Đang tải ${fileLabel}...`);
  const res = await fetch(`${path}?t=${Date.now()}`, { cache: "no-store" });
  if (!res.ok) throw new Error(`Không tải được "${path}" (HTTP ${res.status}).`);
  return new Uint8Array(await res.arrayBuffer());
}

async function assertValidEspImage(bytes, offset, limit, fileLabel) {
  const end = Math.min(bytes.length, limit);
  if (offset + 24 > end) throw new Error(`${fileLabel}: tệp quá ngắn.`);
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const segments = bytes[offset + 1];
  const digestFlag = bytes[offset + 23];
  if (bytes[offset] !== 0xe9 || view.getUint16(offset + 12, true) !== 32 || segments < 1 || segments > 16 || digestFlag > 1) {
    throw new Error(`${fileLabel}: sai định dạng ảnh ESP32-S31 (magic=0x${bytes[offset].toString(16)}, chip_id=${view.getUint16(offset + 12, true)}).`);
  }
  let cursor = offset + 24;
  let checksum = 0xef;
  for (let s = 0; s < segments; s++) {
    if (cursor + 8 > end) throw new Error(`${fileLabel}: hỏng header segment.`);
    const len = view.getUint32(cursor + 4, true);
    cursor += 8;
    if (len > end - cursor) throw new Error(`${fileLabel}: segment vượt kích thước tệp.`);
    for (let i = cursor; i < cursor + len; i++) checksum ^= bytes[i];
    cursor += len;
  }
  const checksumAt = offset + Math.floor((cursor - offset) / 16) * 16 + 15;
  if (checksumAt >= end || bytes[checksumAt] !== checksum) {
    throw new Error(`${fileLabel}: sai XOR checksum ảnh ESP.`);
  }
  if (digestFlag) {
    const digestAt = checksumAt + 1;
    if (digestAt + 32 > end) throw new Error(`${fileLabel}: thiếu SHA-256 ảnh.`);
    const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes.subarray(offset, digestAt)));
    if (!digest.every((v, idx) => v === bytes[digestAt + idx])) {
      throw new Error(`${fileLabel}: sai SHA-256 nội ảnh ESP.`);
    }
  }
}

async function resetIntoApp() {
  try { await transport.setDTR(false); } catch (_) {}
  try {
    await transport.setRTS(true);
    await sleepMs(200);
    await transport.setRTS(false);
    await sleepMs(800);
    return true;
  } catch (e) {
    terminal.writeLine(`[!] Xung reset RTS lỗi: ${e.message || e}`);
  }
  try {
    await esploader.after("hard_reset");
    await sleepMs(800);
    return true;
  } catch (_) {
    return false;
  }
}

async function releasePortAfterFlash() {
  await disconnectDevice(true);
  terminal.writeLine("[*] Đã nhả cổng USB (sẵn sàng cho Boot Monitor nếu cần).");
}

// ============================================================================
// Backup / Restore & Flash Execution
// ============================================================================

function makeBackupFilename() {
  const now = new Date();
  const pad = (n) => String(n).padStart(2, "0");
  return `metalio4p-backup-${now.getFullYear()}${pad(now.getMonth() + 1)}${pad(now.getDate())}-${pad(now.getHours())}${pad(now.getMinutes())}.bin`;
}

function triggerDownloadBlob(blob, filename) {
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}

function triggerBinaryDownload(uint8Data, filename) {
  triggerDownloadBlob(new Blob([uint8Data], { type: "application/octet-stream" }), filename);
}

async function buildAppOnlySegments(artifacts) {
  const appArt = artifacts.app;
  const appBytes = await fetchReleaseBinary(appArt.path || `./releases/${appArt.file}`, appArt.file);
  await verifyBufferWithManifest(appArt.file, appBytes, appArt.sha256);
  await assertValidEspImage(appBytes, 0, OTA_0_MAX_BYTES, appArt.file);
  terminal.writeLine("[*] Chuẩn bị Cập Nhật Ứng Dụng @ 0x10000 + xóa 8 KiB otadata @ 0xD000.");
  return [
    { data: appBytes, address: APP_DEFAULT_OFFSET },
    { data: new Uint8Array(OTADATA_SIZE).fill(0xff), address: OTADATA_OFFSET }
  ];
}

async function buildFullSplitSegments(artifacts) {
  const specs = [
    { art: artifacts.bootloader, addr: 0x2000, fallback: "bootloader.bin", espLimit: 0x6000 },
    { art: artifacts.partitions, addr: 0x8000, fallback: "partitions.bin" },
    { art: artifacts.ota_data_initial, addr: OTADATA_OFFSET, fallback: "ota_data_initial.bin" },
    { art: artifacts.app, addr: APP_DEFAULT_OFFSET, fallback: "zOnhand_metalio47_firmware.bin", espLimit: OTA_0_MAX_BYTES }
  ];
  const segments = [];
  for (const item of specs) {
    const fname = item.art?.file || item.fallback;
    const bytes = await fetchReleaseBinary(item.art?.path || `./releases/${fname}`, fname);
    await verifyBufferWithManifest(fname, bytes, item.art?.sha256 || "");
    if (item.espLimit) await assertValidEspImage(bytes, 0, item.espLimit, fname);
    segments.push({ data: bytes, address: item.addr });
  }
  // Làm sạch 256 KiB NVS @ 0xFB0000 chuẩn dpReader >= 1.4.2 / zOnhand v0.0.7
  segments.push({ data: new Uint8Array(NVS_256K_SIZE).fill(0xff), address: NVS_256K_OFFSET });
  terminal.writeLine("[*] Đã thêm bước làm sạch 256 KiB NVS @ 0xFB0000 (0x40000 bytes 0xFF).");
  return segments;
}

async function performBackup16MB() {
  if (!esploader.IS_STUB) {
    throw new Error("Sao lưu 16 MB cần chế độ Stub (460,800 hoặc 115,200 Stub).");
  }
  setDeviceVisualState("busy", "SAO LƯU 16MB", "Đang đọc ROM...", "Đang sao lưu 16 MB...", "state-busy");
  progressStatus.textContent = "Đang sao lưu toàn bộ 16 MB ROM của máy (mất khoảng 1–2 phút, giữ nguyên cáp USB)...";
  const t0 = Date.now();
  const dump = await esploader.readFlash(0, FLASH_16MB_BYTES, (_p, readBytes, totalBytes) => {
    updateProgress(readBytes, totalBytes, t0, "Đang sao lưu 16 MB ROM cũ");
  });
  const sha256 = await computeSha256Hex(dump);
  const filename = makeBackupFilename();
  terminal.writeLine(`[+] Sao lưu xong ${dump.length.toLocaleString()} B · SHA256=${sha256}`);
  triggerBinaryDownload(dump, filename);
  hasSessionBackup = true;
  backupVerifiedPill.style.display = "inline-flex";
  setProgressComplete("Sao lưu 16 MB hoàn tất", `Đã tải về ${filename} trong thư mục Downloads.`);
  setDeviceVisualState("connected", "SẴN SÀNG", macAddrEl.textContent, "Đã kết nối ✓", "state-ok");
  return filename;
}

async function performRestoreFromFile(file) {
  if (!file || file.size === 0 || file.size > FLASH_16MB_BYTES) {
    throw new Error("Chọn tệp backup .bin hợp lệ (tối đa 16 MB).");
  }
  const buffer = new Uint8Array(await file.arrayBuffer());
  const sha = await computeSha256Hex(buffer);
  if (!confirm(
    `Xác nhận KHÔI PHỤC toàn bộ Flash từ 0x0?\n` +
    `Tệp: ${file.name} (${formatBytesMB(file.size)} MB)\n` +
    `SHA-256: ${sha}\n\n` +
    "Máy sẽ quay lại đúng nguyên bản bản sao lưu cũ (bao gồm dpReader 1.8.9-vn nếu bạn sao lưu từ bản đó). Không rút cáp USB!"
  )) {
    return false;
  }
  setDeviceVisualState("busy", "KHÔI PHỤC 0x0", file.name.slice(0, 16), "Đang khôi phục...", "state-busy");
  progressStatus.textContent = "Đang ghi lại toàn bộ bản sao lưu vào Flash 16 MB (không rút cáp)...";
  await writeFlashSegments([{ data: buffer, address: 0x0 }], "Đang khôi phục Backup 16 MB");
  setProgressComplete("Khôi phục hoàn tất 100%", "Đang khởi động lại về firmware cũ...");
  const resetOk = await resetIntoApp();
  await releasePortAfterFlash();
  alert(resetOk
    ? "Khôi phục thành công 100%! Máy đang khởi động lại về firmware cũ."
    : "Khôi phục xong! Hãy rút cáp USB và nhấn giữ Nguồn ~3 giây để mở máy.");
  return true;
}

async function writeFlashSegments(segments, actionLabel) {
  const totalBytes = segments.reduce((sum, seg) => sum + seg.data.length, 0);
  const offsets = [];
  let acc = 0;
  for (const seg of segments) { offsets.push(acc); acc += seg.data.length; }
  const t0 = Date.now();
  await esploader.writeFlash({
    fileArray: segments,
    flashSize: "keep",
    eraseAll: false,
    compress: Boolean(esploader.IS_STUB),
    reportProgress: (idx, written) => updateProgress(Math.min(totalBytes, (offsets[idx] || 0) + written), totalBytes, t0, actionLabel)
  });
}

backupBtn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;
  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    await performBackup16MB();
  } catch (err) {
    terminal.writeLine(`[!] Lỗi sao lưu 16 MB: ${err.message || err}`);
    setProgressError("Sao lưu thất bại", err.message || String(err));
    alert(`Sao lưu 16 MB thất bại: ${err.message || err}`);
  } finally {
    isBusy = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});

// Single listener for Quay Đầu ota_0
rollbackOta0Btn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;
  if (!confirm("Quay đầu về khe ota_0 (0x10000)?\nThao tác chỉ xóa 8 KiB otadata (0xD000), giữ nguyên dữ liệu sách & NVS.")) return;
  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    setDeviceVisualState("busy", "QUAY ĐẦU ota_0", "Xóa 0xD000...", "Đang trỏ về ota_0...", "state-busy");
    progressStatus.textContent = "Đang xóa 8 KiB otadata tại 0xD000 để ép bootloader chạy khe ota_0...";
    await writeFlashSegments([{ data: new Uint8Array(OTADATA_SIZE).fill(0xff), address: OTADATA_OFFSET }], "Quay đầu về ota_0");
    setProgressComplete("Quay đầu hoàn tất", "Bootloader sẽ khởi động từ khe ota_0...");
    const resetOk = await resetIntoApp();
    await releasePortAfterFlash();
    alert(resetOk ? "Đã quay đầu về ota_0! Thiết bị đang khởi động lại." : "Đã ghi 0xD000! Giữ Nguồn ~3s để khởi động lại.");
  } catch (err) {
    terminal.writeLine(`[!] Lỗi quay đầu ota_0: ${err.message || err}`);
    setProgressError("Quay đầu thất bại", err.message || String(err));
    alert(`Quay đầu thất bại: ${err.message || err}`);
  } finally {
    isBusy = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});

restoreBtn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;
  const file = restoreFileInput.files?.[0];
  if (!file) {
    alert("Hãy chọn tệp backup .bin trước khi bấm Khôi Phục.");
    return;
  }
  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    await performRestoreFromFile(file);
  } catch (err) {
    terminal.writeLine(`[!] Lỗi khôi phục: ${err.message || err}`);
    setProgressError("Khôi phục thất bại", err.message || String(err));
    alert(`Khôi phục thất bại: ${err.message || err}`);
  } finally {
    isBusy = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});

flashBtn.addEventListener("click", async () => {
  if (!esploader || isBusy || !riskConfirmCheckbox.checked) return;

  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    setDeviceVisualState("busy", "KIỂM TRA...", "SHA-256 & Image", "Đang kiểm tra...", "state-busy");
    progressStatus.textContent = "Đang chuẩn bị kiểm tra toàn vẹn firmware trước khi ghi...";

    const artifacts = manifestData.artifacts;
    const wantAutoBackup = Boolean(autoBackupBeforeFlash?.checked) && !hasSessionBackup;

    if (radioApp.checked && detectedPartitionLayout !== "new") {
      throw new Error(`Phân vùng máy là "${detectedPartitionLayout}", không hỗ trợ Cập Nhật Ứng Dụng (yêu cầu 256 KiB NVS @ 0xFB0000). Hãy chọn Nạp Toàn Phần.`);
    }

    if (radioFull.checked) {
      const backupNote = hasSessionBackup
        ? "✓ Đã sao lưu 16 MB trong phiên này."
        : (wantAutoBackup && esploader.IS_STUB
          ? "✓ Sẽ tự động sao lưu 16 MB ROM về máy trước khi ghi Flash."
          : "⚠ Bạn CHƯA sao lưu 16 MB trong phiên này!");
      if (!confirm(`Xác nhận NẠP TOÀN PHẦN 0x0 (ghi đè bootloader, phân vùng & làm sạch 256 KiB NVS @ 0xFB0000)?\n${backupNote}`)) {
        setDeviceVisualState("connected", "SẴN SÀNG", macAddrEl.textContent, "Đã kết nối ✓", "state-ok");
        progressStatus.textContent = "Đã hủy thao tác.";
        return;
      }
    }

    let backupFilename = "";
    if (wantAutoBackup) {
      if (esploader.IS_STUB) {
        backupFilename = await performBackup16MB();
      } else {
        terminal.writeLine("[!] Chế độ --no-stub không hỗ trợ tự động sao lưu 16 MB.");
        if (!confirm("Chế độ --no-stub không hỗ trợ tự động sao lưu 16 MB. Bạn vẫn muốn tiếp tục ghi Flash không?")) {
          setDeviceVisualState("connected", "SẴN SÀNG", macAddrEl.textContent, "Đã kết nối ✓", "state-ok");
          progressStatus.textContent = "Đã hủy thao tác.";
          return;
        }
      }
    }

    setDeviceVisualState("busy", "KIỂM TRA...", "SHA-256 & Image", "Đang kiểm tra...", "state-busy");
    progressStatus.textContent = "Đang tải và xác thực SHA-256 firmware trước khi ghi...";

    let fileArray = [];
    if (radioApp.checked) {
      fileArray = await buildAppOnlySegments(artifacts);
    } else if (radioFull.checked) {
      if (fullVariantSplit.checked) {
        fileArray = await buildFullSplitSegments(artifacts);
      } else {
        const fullArt = artifacts.full;
        const fullBytes = await fetchReleaseBinary(fullArt.path || `./releases/${fullArt.file}`, fullArt.file);
        await verifyBufferWithManifest(fullArt.file, fullBytes, fullArt.sha256);
        await assertValidEspImage(fullBytes, 0x2000, 0x8000, "bootloader in full image");
        await assertValidEspImage(fullBytes, 0x10000, 0x510000, "app in full image");
        fileArray.push({ data: fullBytes, address: 0x0 });
      }
    } else if (radioCustom.checked) {
      const file = customFileInput.files?.[0];
      if (!file) throw new Error("Hãy chọn file .bin trước.");
      const rawOffset = (customOffsetInput.value || "").trim();
      if (!/^(0x)?[0-9a-fA-F]+$/.test(rawOffset)) throw new Error(`Offset không hợp lệ: "${rawOffset}"`);
      const offset = parseInt(rawOffset, 16);
      if (!Number.isFinite(offset) || offset < 0 || offset >= FLASH_16MB_BYTES) throw new Error("Offset vượt quá 16 MB.");
      const customBytes = new Uint8Array(await file.arrayBuffer());
      await verifyBufferWithManifest(file.name, customBytes, "");
      if (offset === APP_DEFAULT_OFFSET) await assertValidEspImage(customBytes, 0, OTA_0_MAX_BYTES, file.name);
      fileArray.push({ data: customBytes, address: offset });
      if (offset === APP_DEFAULT_OFFSET && customClearOtaCheckbox.checked) {
        fileArray.push({ data: new Uint8Array(OTADATA_SIZE).fill(0xff), address: OTADATA_OFFSET });
      }
    }

    setDeviceVisualState("busy", "ĐANG NẠP", "Không rút cáp", "Đang ghi Flash...", "state-busy");
    progressStatus.textContent = "Đang ghi dữ liệu vào Flash ESP32-S31...";
    await writeFlashSegments(fileArray, "Đang nạp Firmware");

    terminal.writeLine("[+] Nạp xong! Đang phát xung reset S31 (DTR=false, RTS 200ms)...");
    setProgressComplete("Nạp hoàn tất 100%", "Đang khởi động lại Metalio 4.7 Plus...");
    const resetOk = await resetIntoApp();
    await releasePortAfterFlash();

    const postHint = "Bấm 'Theo Dõi Log Khởi Động (Serial 115200)' bên dưới nếu muốn xem log boot.";
    progressStatus.textContent = resetOk
      ? `Nạp firmware hoàn tất! Thiết bị đang khởi động lại. ${postHint}`
      : `Ghi Flash hoàn tất! Giữ Nguồn ~3s để bật máy. ${postHint}`;

    const backupNote = backupFilename
      ? `\n• File sao lưu ROM gốc 16 MB đã lưu tại Downloads/${backupFilename}.`
      : "";
    alert(
      (resetOk
        ? "Nạp firmware thành công! Thiết bị đang khởi động lại vào zOnhand OS."
        : "Nạp xong! Hãy rút cáp USB và nhấn giữ Nguồn ~3 giây để khởi động lại.") +
      backupNote +
      "\n• Có thể bấm 'Theo Dõi Log Khởi Động (Serial 115200)' ngay bên dưới để kiểm tra log boot."
    );
  } catch (err) {
    terminal.writeLine(`[!] LỖI: ${err.message || err}`);
    setProgressError("Nạp thất bại", err.message || String(err));
    if (esploader) setDeviceVisualState("connected", "LỖI NẠP", macAddrEl.textContent, "Có lỗi", "state-err");
    alert(`Nạp thất bại:\n${err.message || err}`);
  } finally {
    isBusy = false;
    resetRiskAgreement();
    updateActionButtonsConnected(Boolean(esploader));
  }
});

// ============================================================================
// Live Serial Boot Monitor (115200 baud) & Diagnostic Report Exporter
// ============================================================================

function setBootMonitorPill(kind, label) {
  bootMonitorStatus.className = "status-pill";
  if (kind === "ok") bootMonitorStatus.classList.add("status-ok");
  else if (kind === "error") bootMonitorStatus.classList.add("status-error");
  else if (kind === "checking") bootMonitorStatus.classList.add("status-checking");
  bootMonitorStatusText.textContent = label;
}

function inspectBootLogLine(line) {
  if (/guru meditation|stack overflow|abort\(\)|backtrace:|panic'ed|loadprohibited|storeprohibited|instrfetchprohibited/i.test(line)) {
    bootMonitorHealth = "panic";
    setBootMonitorPill("error", "⚠ Phát hiện Panic/Crash!");
    return;
  }
  if (bootMonitorHealth !== "panic" && /ui ready/i.test(line)) {
    bootMonitorHealth = "ready";
    setBootMonitorPill("ok", "✓ Khởi động thành công");
    return;
  }
  if (bootMonitorHealth === "listening" && /boot_state|psram|vcom/i.test(line)) {
    setBootMonitorPill("checking", "Đang khởi động ESP-IDF...");
  }
}

function appendBootLogLine(cleanLine) {
  const stamped = `[${nowStamp()}] [BOOT] ${cleanLine}`;
  bootMonitorLog.push(stamped);
  if (bootMonitorLog.length > 5000) bootMonitorLog.shift();
  terminalEl.textContent += `${stamped}\n`;
  terminalEl.scrollTop = terminalEl.scrollHeight;
  inspectBootLogLine(cleanLine);
}

async function stopBootMonitor(quiet = false) {
  if (!bootMonitorActive && !bootMonitorPort) return;
  bootMonitorStopping = true;
  try {
    if (bootMonitorReader) {
      try { await bootMonitorReader.cancel(); } catch (_) {}
    }
    if (bootMonitorPipeClosed) {
      try { await bootMonitorPipeClosed.catch(() => {}); } catch (_) {}
    }
    if (bootMonitorReader) {
      try { bootMonitorReader.releaseLock(); } catch (_) {}
    }
    if (bootMonitorPort) {
      try { await bootMonitorPort.close(); } catch (_) {}
    }
  } finally {
    bootMonitorReader = null;
    bootMonitorPipeClosed = null;
    bootMonitorPort = null;
    bootMonitorActive = false;
    bootMonitorStopping = false;
    updateActionButtonsConnected(Boolean(esploader));
    if (bootMonitorHealth === "listening") {
      bootMonitorHealth = "idle";
      setBootMonitorPill("idle", "Đã dừng theo dõi");
    }
    if (!quiet) {
      terminal.writeLine("[MON] Đã dừng theo dõi Serial 115200.");
    }
  }
}

async function readBootMonitorLoop(port) {
  if (!port.readable) throw new Error("Cổng Serial không hỗ trợ đọc dữ liệu.");
  const decoder = new TextDecoderStream("utf-8", { fatal: false });
  bootMonitorPipeClosed = port.readable.pipeTo(decoder.writable);
  bootMonitorReader = decoder.readable.getReader();

  let lineBuf = "";
  try {
    while (true) {
      const { value, done } = await bootMonitorReader.read();
      if (done) break;
      if (value) {
        lineBuf += value;
        let nlIdx = lineBuf.indexOf("\n");
        while (nlIdx !== -1) {
          const rawLine = lineBuf.slice(0, nlIdx).replace(/\r$/, "");
          lineBuf = lineBuf.slice(nlIdx + 1);
          if (rawLine.length > 0) appendBootLogLine(rawLine);
          nlIdx = lineBuf.indexOf("\n");
        }
      }
    }
  } catch (err) {
    if (!bootMonitorStopping) {
      terminal.writeLine(`[MON] Ngắt luồng Serial: ${err.message || err}`);
    }
  } finally {
    if (lineBuf.trim().length > 0) {
      appendBootLogLine(lineBuf.replace(/\r$/, ""));
    }
    if (bootMonitorPipeClosed) {
      await bootMonitorPipeClosed.catch(() => {});
    }
    if (bootMonitorReader) {
      try { bootMonitorReader.releaseLock(); } catch (_) {}
    }
    if (bootMonitorPort === port) {
      try { await port.close(); } catch (_) {}
      bootMonitorPort = null;
      bootMonitorReader = null;
      bootMonitorPipeClosed = null;
      bootMonitorActive = false;
      updateActionButtonsConnected(Boolean(esploader));
      if (bootMonitorHealth === "listening") {
        bootMonitorHealth = "idle";
        setBootMonitorPill("idle", "Cổng đã đóng");
      }
    }
  }
}

bootMonitorBtn.addEventListener("click", async () => {
  if (isBusy || bootMonitorActive) return;
  try {
    // Must invoke requestPort() directly inside synchronous user click gesture
    const port = await navigator.serial.requestPort({});

    if (transport || esploader) {
      await disconnectDevice(true);
      await sleepMs(150);
    }

    if (!port.readable && !port.writable) {
      await port.open({ baudRate: 115200 });
    }

    bootMonitorPort = port;
    bootMonitorActive = true;
    bootMonitorStopping = false;
    bootMonitorHealth = "listening";
    bootMonitorLog = [`[${nowStamp()}] === BẮT ĐẦU THEO DÕI SERIAL 115200 ===`];

    setBootMonitorPill("checking", "Đang lắng nghe 115200...");
    updateActionButtonsConnected(Boolean(esploader));
    terminal.writeLine("[MON] Đã mở Serial 115200 baud — đang lắng nghe log khởi động ESP-IDF...");

    // Run read loop without blocking UI handler
    readBootMonitorLoop(port).catch((err) => {
      if (!bootMonitorStopping) {
        terminal.writeLine(`[MON] Lỗi đọc Serial: ${err.message || err}`);
      }
    });
  } catch (err) {
    if (err?.name !== "NotFoundError") {
      terminal.writeLine(`[MON] Không mở được Boot Monitor: ${err.message || err}`);
      setBootMonitorPill("error", "Lỗi mở cổng Serial");
      alert(`Không thể mở Serial Boot Monitor: ${err.message || err}`);
    }
    bootMonitorActive = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});

bootMonitorStopBtn.addEventListener("click", async () => {
  await stopBootMonitor(false);
});

function makeDiagFilename() {
  const now = new Date();
  const pad = (n) => String(n).padStart(2, "0");
  return `zonhand-debug-report-${now.getFullYear()}${pad(now.getMonth() + 1)}${pad(now.getDate())}-${pad(now.getHours())}${pad(now.getMinutes())}.txt`;
}

downloadDiagBtn.addEventListener("click", () => {
  const now = new Date();
  const platform = navigator.userAgentData?.platform || navigator.platform || "unknown";
  const verLabel = manifestData.debug_build || `v${manifestData.version}`;
  const partLines = lastDeviceTelemetry.partitions.length > 0
    ? lastDeviceTelemetry.partitions.map((p) =>
      `  - ${p.name.padEnd(12)} | type=${p.type} subtype=${p.subtype} | offset=0x${p.offset.toString(16).padStart(6, "0")} | size=0x${p.size.toString(16)} (${formatSizeKiB(p.size)})`
    )
    : ["  (Chưa đọc hoặc chưa kết nối thiết bị)"];

  const artifactLines = Object.entries(manifestData.artifacts || {}).map(([key, art]) =>
    `  - ${key.padEnd(16)} | ${art.file || "?"} | offset=${art.offset || "?"} | size=${art.size || 0} B | sha256=${art.sha256 || "n/a"}`
  );

  const report = [
    "====================================================================",
    "zOnhand OS Flasher — Diagnostic Telemetry & Boot Report",
    "====================================================================",
    `Flasher UI Version : ${FLASHER_VERSION}`,
    `Manifest Version   : ${verLabel}`,
    `Generated At       : ${now.toISOString()} (${now.toLocaleString()})`,
    `OS Platform        : ${platform}`,
    `User Agent         : ${navigator.userAgent}`,
    `Web Serial API     : ${"serial" in navigator ? "Supported" : "Unsupported"}`,
    "",
    "--- Connected / Last Scanned Device ---",
    `Chip               : ${lastDeviceTelemetry.chipName}`,
    `MAC Address        : ${lastDeviceTelemetry.mac}`,
    `Mode / Baud        : ${lastDeviceTelemetry.connMode}`,
    `Detected Layout    : ${lastDeviceTelemetry.layout}`,
    `Scanned At         : ${lastDeviceTelemetry.scannedAt || "n/a"}`,
    "Decoded 0x8000 Partition Table:",
    ...partLines,
    "",
    "--- Manifest Firmware Artifacts ---",
    ...artifactLines,
    "",
    "--- Flasher Action Log ---",
    ...(flasherActionLog.length > 0 ? flasherActionLog : ["  (No timestamped actions recorded)"]),
    "",
    "--- Full Console Output ---",
    terminalEl.textContent || "(Empty)",
    "",
    "--- Serial Boot Monitor Log (115200 baud) ---",
    `Boot Monitor Status: ${bootMonitorStatusText.textContent} (health=${bootMonitorHealth})`,
    ...(bootMonitorLog.length > 0 ? bootMonitorLog : ["  (Chưa thu thập log Boot Monitor trong phiên này)"]),
    ""
  ].join("\n");

  const fname = makeDiagFilename();
  triggerDownloadBlob(new Blob([report], { type: "text/plain;charset=utf-8" }), fname);
  terminal.writeLine(`[+] Đã xuất báo cáo chẩn đoán: ${fname}`);
});

// Initialize Step 2 & button states cleanly on load
applyPartitionGuidance("unscanned", []);
updateActionButtonsConnected(false);
