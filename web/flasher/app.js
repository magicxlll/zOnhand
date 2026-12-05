import { ESPLoader, Transport } from "./esptool-bundle.js";

const FLASH_16MB_BYTES = 16 * 1024 * 1024;
const OTA_0_MAX_BYTES = 5 * 1024 * 1024;
const NVS_OFFSET = 0x9000;
const NVS_SIZE = 0x4000;
const OTADATA_OFFSET = 0xd000;
const OTADATA_SIZE = 0x2000;
const APP_DEFAULT_OFFSET = 0x10000;

const DEFAULT_MANIFEST = {
  version: "2.0.0-zn",
  notes: "zOnhand OS · Metalio E-Ink 4.7 Plus (ESP32-S31).",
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
const partitionGuidanceLine = document.getElementById("partition-guidance-line");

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
const riskConfirmCheckbox = document.getElementById("risk-confirm-checkbox");
const flashBtn = document.getElementById("flash-btn");

const progressLabel = document.getElementById("progress-label");
const progressPercent = document.getElementById("progress-percent");
const progressBarFill = document.getElementById("progress-bar-fill");
const progressBytes = document.getElementById("progress-bytes");
const progressSpeed = document.getElementById("progress-speed");
const progressStatus = document.getElementById("progress-status");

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

const expressInstallBtn = document.getElementById("express-install-btn");
const expressRestoreBtn = document.getElementById("express-restore-btn");
const expressRestoreFile = document.getElementById("express-restore-file");
const expressAutoBackup = document.getElementById("express-auto-backup");
const expressStatusBanner = document.getElementById("express-status-banner");
const expStepConnect = document.getElementById("exp-step-connect");
const expStepScan = document.getElementById("exp-step-scan");
const expStepBackup = document.getElementById("exp-step-backup");
const expStepFlash = document.getElementById("exp-step-flash");

// Runtime state
let device = null;
let transport = null;
let esploader = null;
let isBusy = false;
let hasSessionBackup = false;
let detectedPartitionLayout = "unscanned"; // legacy | new | rc | blank | unknown | unscanned
let manifestData = structuredClone(DEFAULT_MANIFEST);

const terminal = {
  clean() { terminalEl.textContent = ""; },
  writeLine(line) {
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
  if (expressInstallBtn) expressInstallBtn.disabled = true;
  if (expressRestoreBtn) expressRestoreBtn.disabled = true;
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
// Partition Table Scanner (Modeled after dpreader.pages.dev 0x8000 safety)
// ============================================================================

function classifyS31Partitions(raw) {
  const data = new Uint8Array(raw);
  if (data.length !== 0x1000) return "unreadable";
  if (data.every((v) => v === 0xff)) return "blank";
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  const found = new Map();
  let off = 0;
  for (; off + 32 <= data.length && view.getUint16(off, true) === 0x50aa; off += 32) {
    const label = String.fromCharCode(...data.subarray(off + 12, off + 28)).split("\0")[0];
    if (found.has(label) || view.getUint32(off + 28, true) !== 0) return "unknown";
    found.set(label, [data[off + 2], data[off + 3], view.getUint32(off + 4, true), view.getUint32(off + 8, true)].join(","));
  }
  const common = {
    otadata: [1, 0, 0xd000, 0x2000],
    phy_init: [1, 1, 0xf000, 0x1000],
    ota_0: [0, 16, 0x10000, 0x500000],
    ota_1: [0, 17, 0x510000, 0x500000],
    coredump: [1, 3, 0xff0000, 0x10000]
  };
  if (Object.entries(common).some(([name, shape]) => found.get(name) !== shape.join(","))) return "unknown";
  const legacyNvs = [1, 2, 0x9000, 0x4000].join(",");
  if (found.size === 7 && found.get("nvs") === legacyNvs && found.get("storage") === [1, 129, 0xa10000, 0x5e0000].join(",")) {
    return "legacy";
  }
  if (found.get("nvs") === [1, 2, 0xfb0000, 0x40000].join(",") && found.get("storage") === [1, 129, 0xa10000, 0x5a0000].join(",")) {
    if (found.size === 7) return "new";
    if (found.size === 8 && found.get("nvs_old") === legacyNvs) return "rc";
  }
  return "unknown";
}

function applyPartitionGuidance(layout) {
  detectedPartitionLayout = layout;
  const appAllowed = (layout === "legacy" || layout === "unscanned");

  radioApp.disabled = !appAllowed;
  cardModeApp.classList.toggle("is-disabled", !appAllowed);

  if (layout === "legacy") {
    partitionStatusText.textContent = "Chuẩn 16 KiB NVS ✓ (Tương thích App-only)";
    partitionGuidanceLine.innerHTML = "Máy đang dùng layout <strong>16 KiB NVS</strong> chuẩn: có thể chọn <strong>Nạp Ứng Dụng</strong> để giữ nguyên sách và VCOM.";
    radioApp.checked = true;
  } else if (layout === "new" || layout === "rc") {
    partitionStatusText.textContent = "dpReader >= 1.4.2 (256 KiB NVS) — Cần Nạp Toàn Phần";
    partitionGuidanceLine.innerHTML = "Phát hiện phân vùng <strong>NVS 256 KiB (dpReader mới)</strong>: hệ thống tự khóa chế độ App-only. Hãy <strong>Sao lưu 16 MB</strong> ở Bước 1 rồi chọn <strong>Nạp Toàn Phần 0x0</strong>.";
    if (radioApp.checked) radioFull.checked = true;
  } else if (layout === "blank") {
    partitionStatusText.textContent = "Flash trống — Cần Nạp Toàn Phần";
    partitionGuidanceLine.innerHTML = "Flash chưa có bảng phân vùng: chọn <strong>Nạp Toàn Phần 0x0</strong>.";
    if (radioApp.checked) radioFull.checked = true;
  } else if (layout === "unknown") {
    partitionStatusText.textContent = "Máy gốc CloudZao / Layout lạ — Cần Nạp Toàn Phần";
    partitionGuidanceLine.innerHTML = "Phân vùng khác chuẩn zOnhand: hãy <strong>Sao lưu 16 MB ROM</strong> ở Bước 1 trước, sau đó chọn <strong>Nạp Toàn Phần 0x0</strong>.";
    if (radioApp.checked) radioFull.checked = true;
  } else if (layout === "unreadable") {
    partitionStatusText.textContent = "Chưa đọc được 0x8000 (chế độ --no-stub)";
    partitionGuidanceLine.innerHTML = "Không đọc bảng phân vùng qua Stub. Khuyên dùng kết nối Stub (460,800) để tự kiểm <code>0x8000</code> hoặc chọn <strong>Nạp Toàn Phần</strong>.";
  } else {
    partitionStatusText.textContent = "Chờ đọc khi kết nối...";
    partitionGuidanceLine.innerHTML = "Sau khi kết nối ở Bước 1, hệ thống tự quét <code>0x8000</code> để đề xuất chế độ an toàn nhất.";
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
  return { baudrate: parseInt(val, 10) || 460800, noStub: false };
}

function setExpressPipeline(states = {}) {
  const map = {
    connect: expStepConnect,
    scan: expStepScan,
    backup: expStepBackup,
    flash: expStepFlash
  };
  for (const [k, el] of Object.entries(map)) {
    if (el && states[k]) el.setAttribute("data-state", states[k]);
  }
}

function describePartitionLayout(layout) {
  switch (layout) {
    case "legacy":
      return "dpReader <= 1.4.1 / zOnhand (16 KiB NVS) — giữ VCOM & sách";
    case "new":
    case "rc":
      return "dpReader >= 1.4.2 / 1.8.9-vn Plus (256 KiB NVS) — Nạp Toàn Phần sạch NVS";
    case "blank":
      return "Flash trống — Nạp Toàn Phần";
    case "unknown":
      return "Máy gốc CloudZao hoặc phân vùng khác — Nạp Toàn Phần";
    default:
      return "Chế độ an toàn — Nạp Toàn Phần";
  }
}

function updateActionButtonsConnected(connected) {
  const serialOk = "serial" in navigator;
  connectBtn.style.display = connected ? "none" : "inline-flex";
  disconnectBtn.style.display = connected ? "inline-flex" : "none";
  backupBtn.disabled = !connected || isBusy;
  rollbackOta0Btn.disabled = !connected || isBusy;
  restoreBtn.disabled = !connected || isBusy || !restoreFileInput.files?.length;
  baudRateSelect.disabled = connected || isBusy;
  if (expressInstallBtn) expressInstallBtn.disabled = !serialOk || isBusy;
  if (expressRestoreBtn) expressRestoreBtn.disabled = !serialOk || isBusy;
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
    applyPartitionGuidance("unscanned");
    setDeviceVisualState("disconnected", "CHỜ USB", "ESP32-S31", "Chưa kết nối", "state-idle");
    updateActionButtonsConnected(false);
    if (!quiet) terminal.writeLine("[*] Đã ngắt kết nối thiết bị.");
  }
}

async function connectAndIdentifyDevice({ baudrate, noStub }) {
  terminal.clean();
  resetRiskAgreement();
  terminal.writeLine("[*] Mở hộp thoại chọn cổng Web Serial...");
  device = await navigator.serial.requestPort({});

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

  chipNameEl.textContent = chipName || "ESP32-S31";
  macAddrEl.textContent = mac;
  connModeText.textContent = esploader.IS_STUB ? `Stub · ${baudrate} baud` : "ROM --no-stub";

  let layout = "unreadable";
  if (esploader.IS_STUB) {
    try {
      terminal.writeLine("[*] Đang đọc bảng phân vùng tại 0x8000...");
      const tbl = await esploader.readFlash(0x8000, 0x1000);
      layout = classifyS31Partitions(tbl);
      terminal.writeLine(`[+] Phân vùng 0x8000: ${layout}`);
    } catch (e) {
      terminal.writeLine(`[!] Không đọc được 0x8000: ${e.message || e}`);
      layout = "unreadable";
    }
  }
  applyPartitionGuidance(layout);

  setDeviceVisualState("connected", "SẴN SÀNG", mac, "Đã kết nối ✓", "state-ok");
  updateActionButtonsConnected(true);
  progressStatus.textContent = `Đã kết nối ESP32-S31 (${describePartitionLayout(layout)}).`;
  return { chipName, mac, layout };
}

connectBtn.addEventListener("click", async () => {
  if (isBusy) return;
  try {
    const sel = parseConnectionSelection();
    await connectAndIdentifyDevice(sel);
  } catch (error) {
    terminal.writeLine(`[!] Lỗi kết nối: ${error.message || error}`);
    await disconnectDevice(true);
    alert(
      `Không thể kết nối Metalio 4.7 Plus: ${error.message || error}\n\n` +
      "Gợi ý:\n• Đưa máy về BOOT (Cài đặt → Nạp ROM hoặc giữ AI + Nguồn 3–5s).\n• Mac M4: dùng Hub USB-C → USB-A + cáp USB-A → USB-C."
    );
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
  terminal.writeLine("[*] Đã nhả cổng USB.");
}

// ============================================================================
// Backup / Restore & Flash Execution
// ============================================================================

function makeBackupFilename() {
  const now = new Date();
  const pad = (n) => String(n).padStart(2, "0");
  return `metalio4p-backup-${now.getFullYear()}${pad(now.getMonth() + 1)}${pad(now.getDate())}-${pad(now.getHours())}${pad(now.getMinutes())}.bin`;
}

function triggerBinaryDownload(uint8Data, filename) {
  const url = URL.createObjectURL(new Blob([uint8Data], { type: "application/octet-stream" }));
  const a = document.createElement("a");
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}

async function buildAppOnlySegments(artifacts) {
  const appArt = artifacts.app;
  const appBytes = await fetchReleaseBinary(appArt.path || `./releases/${appArt.file}`, appArt.file);
  await verifyBufferWithManifest(appArt.file, appBytes, appArt.sha256);
  await assertValidEspImage(appBytes, 0, OTA_0_MAX_BYTES, appArt.file);
  terminal.writeLine("[*] Chuẩn bị Nạp Ứng Dụng @ 0x10000 + xóa otadata @ 0xD000.");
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
  // Xóa sạch 16 KiB NVS @ 0x9000 (quan trọng khi chuyển từ dpReader >= 1.4.2 / 1.8.9-vn dùng NVS 256 KiB @ 0xFB0000)
  segments.push({ data: new Uint8Array(NVS_SIZE).fill(0xff), address: NVS_OFFSET });
  terminal.writeLine("[*] Đã thêm bước làm sạch 16 KiB NVS @ 0x9000 để cài đặt sạch trên zOnhand OS.");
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
    "Máy sẽ quay lại đúng nguyên bản bản sao lưu cũ (bao gồm dpReader 1.8.9 nếu bạn sao lưu từ bản đó). Không rút cáp USB!"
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

backupBtn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;
  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    await performBackup16MB();
  } catch (err) {
    setProgressError("Sao lưu thất bại", err.message || String(err));
    alert(`Sao lưu 16 MB thất bại: ${err.message || err}`);
  } finally {
    isBusy = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});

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

restoreBtn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;
  const file = restoreFileInput.files?.[0];
  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    await performRestoreFromFile(file);
  } catch (err) {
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
    progressStatus.textContent = "Đang tải và xác thực firmware trước khi ghi...";

    let fileArray = [];
    const artifacts = manifestData.artifacts;

    if (radioApp.checked) {
      if (detectedPartitionLayout !== "legacy" && detectedPartitionLayout !== "unscanned" && detectedPartitionLayout !== "unreadable") {
        throw new Error(`Phân vùng máy là "${detectedPartitionLayout}", không hỗ trợ Nạp Ứng Dụng. Hãy chọn Nạp Toàn Phần.`);
      }
      fileArray = await buildAppOnlySegments(artifacts);
    } else if (radioFull.checked) {
      const backupWarn = hasSessionBackup ? "✓ Đã sao lưu 16 MB trong phiên này." : "⚠ Bạn CHƯA sao lưu 16 MB trong phiên này!";
      if (!confirm(`Xác nhận NẠP TOÀN PHẦN (ghi đè bootloader, phân vùng & làm sạch NVS)?\n${backupWarn}`)) {
        setDeviceVisualState("connected", "SẴN SÀNG", macAddrEl.textContent, "Đã kết nối ✓", "state-ok");
        progressStatus.textContent = "Đã hủy thao tác.";
        return;
      }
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
    alert(resetOk
      ? "Nạp firmware thành công! Thiết bị đang khởi động lại vào zOnhand OS."
      : "Nạp xong! Hãy rút cáp USB và nhấn giữ Nguồn ~3 giây để khởi động lại.");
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
// Express 1-Click End-User Installer & 1-Click Restore
// ============================================================================

if (expressInstallBtn) {
  expressInstallBtn.addEventListener("click", async () => {
    if (isBusy) return;
    setExpressPipeline({ connect: "idle", scan: "idle", backup: "idle", flash: "idle" });
    try {
      isBusy = true;
      updateActionButtonsConnected(Boolean(esploader));

      if (!esploader) {
        setExpressPipeline({ connect: "active", scan: "idle", backup: "idle", flash: "idle" });
        await connectAndIdentifyDevice({ baudrate: 460800, noStub: false });
      }
      setExpressPipeline({ connect: "done", scan: "done", backup: "idle", flash: "idle" });

      const isLegacy = detectedPartitionLayout === "legacy";
      const wantAutoBackup = Boolean(expressAutoBackup?.checked) && !hasSessionBackup;
      const modeSummary = isLegacy
        ? "Nạp Ứng Dụng (giữ nguyên sách trong máy & hiệu chuẩn VCOM)"
        : "Nạp Toàn Phần chuẩn zOnhand (làm sạch phân vùng 256 KiB cũ -> 16 KiB NVS mới; thẻ nhớ microSD giữ nguyên 100%)";
      const backupLine = wantAutoBackup
        ? "• Bước kế tiếp: Tự động tải về file Sao Lưu 16 MB ROM cũ vào thư mục Downloads (để quay về dpReader 1.8.9 bất cứ lúc nào)."
        : (hasSessionBackup ? "• Đã sao lưu 16 MB trong phiên này." : "• Bỏ qua bước sao lưu tự động theo lựa chọn của bạn.");

      if (!confirm(
        `Đã phát hiện Metalio 4.7 Plus (${macAddrEl.textContent})\n` +
        `Hiện trạng: ${describePartitionLayout(detectedPartitionLayout)}\n\n` +
        `• Chế độ tự động chọn: ${modeSummary}\n` +
        `${backupLine}\n\n` +
        "Bấm OK để bắt đầu tự động và KHÔNG rút cáp USB cho tới khi xong 100%."
      )) {
        progressStatus.textContent = "Đã hủy cài đặt tự động.";
        setExpressPipeline({ connect: "done", scan: "done", backup: "idle", flash: "idle" });
        return;
      }

      let backupFilename = "";
      if (wantAutoBackup) {
        setExpressPipeline({ connect: "done", scan: "done", backup: "active", flash: "idle" });
        backupFilename = await performBackup16MB();
      }
      setExpressPipeline({ connect: "done", scan: "done", backup: "done", flash: "active" });

      setDeviceVisualState("busy", "KIỂM TRA...", "SHA-256", "Đang kiểm chứng...", "state-busy");
      progressStatus.textContent = "Đang kiểm chứng SHA-256 & nạp zOnhand OS vào Metalio 4.7 Plus...";
      const artifacts = manifestData.artifacts;
      const segments = isLegacy
        ? await buildAppOnlySegments(artifacts)
        : await buildFullSplitSegments(artifacts);

      setDeviceVisualState("busy", "ĐANG CÀI", "Không rút cáp", "Đang ghi Flash...", "state-busy");
      await writeFlashSegments(segments, "Đang cài đặt zOnhand OS");

      setExpressPipeline({ connect: "done", scan: "done", backup: "done", flash: "done" });
      setProgressComplete("Cài đặt zOnhand OS hoàn tất 100%!", "Đang khởi động lại Metalio 4.7 Plus...");
      const resetOk = await resetIntoApp();
      await releasePortAfterFlash();

      const backupNote = backupFilename
        ? `\n• File sao lưu ROM gốc 16 MB đã lưu tại Downloads/${backupFilename} (dùng nút "Quay Về Firmware Cũ" bất cứ lúc nào).`
        : "";
      alert(
        (resetOk
          ? "Cài đặt zOnhand OS thành công 100%! Thiết bị đang tự khởi động lại."
          : "Ghi Flash hoàn tất 100%! Hãy rút cáp USB và nhấn giữ nút Nguồn ~3 giây để bật máy.") +
        backupNote +
        "\n• Mẹo E-Ink: Nếu màn hình hơi nhạt sau khi đổi phân vùng từ dpReader 1.8.9, giữ phím Âm lượng lúc bật nguồn để chỉnh VCOM (mặc định 1200 mV)."
      );
    } catch (err) {
      terminal.writeLine(`[!] Lỗi 1-Click Install: ${err.message || err}`);
      const userCancelled = err?.name === "NotFoundError";
      setProgressError(userCancelled ? "Chưa chọn cổng USB" : "Cài đặt chưa hoàn tất", err.message || String(err));
      if (!esploader) {
        setExpressPipeline({ connect: userCancelled ? "idle" : "error", scan: "idle", backup: "idle", flash: "idle" });
        await disconnectDevice(true);
      } else {
        setExpressPipeline({ flash: "error" });
        setDeviceVisualState("connected", "LỖI NẠP", macAddrEl.textContent, "Có lỗi", "state-err");
      }
      if (!userCancelled) {
        alert(
          `Không thể hoàn tất cài đặt tự động:\n${err.message || err}\n\n` +
          "Đừng lo — thiết bị không thể bị brick.\nHãy kiểm tra máy đang ở chế độ BOOT (Cài đặt → Nạp ROM hoặc giữ AI + Nguồn 3–5s) và bấm thử lại."
        );
      } else {
        progressStatus.textContent = "Bạn đã đóng hộp thoại chọn cổng. Hãy bấm lại nút Cài Đặt Tự Động và chọn COM5 (hoặc cu.usbmodem...).";
      }
    } finally {
      isBusy = false;
      updateActionButtonsConnected(Boolean(esploader));
    }
  });
}

if (expressRestoreBtn && expressRestoreFile) {
  expressRestoreBtn.addEventListener("click", () => {
    if (isBusy) return;
    expressRestoreFile.value = "";
    expressRestoreFile.click();
  });

  expressRestoreFile.addEventListener("change", async () => {
    const file = expressRestoreFile.files?.[0];
    if (!file || isBusy) return;
    setExpressPipeline({ connect: "idle", scan: "idle", backup: "idle", flash: "idle" });
    try {
      isBusy = true;
      updateActionButtonsConnected(Boolean(esploader));
      if (!esploader) {
        setExpressPipeline({ connect: "active", scan: "idle", backup: "idle", flash: "idle" });
        await connectAndIdentifyDevice({ baudrate: 460800, noStub: false });
      }
      setExpressPipeline({ connect: "done", scan: "done", backup: "done", flash: "active" });
      const ok = await performRestoreFromFile(file);
      if (ok) {
        setExpressPipeline({ connect: "done", scan: "done", backup: "done", flash: "done" });
      } else {
        progressStatus.textContent = "Đã hủy khôi phục.";
      }
    } catch (err) {
      terminal.writeLine(`[!] Lỗi khôi phục 1-Click: ${err.message || err}`);
      setProgressError("Khôi phục thất bại", err.message || String(err));
      setExpressPipeline({ flash: "error" });
      if (!esploader) await disconnectDevice(true);
      alert(`Khôi phục thất bại:\n${err.message || err}`);
    } finally {
      isBusy = false;
      updateActionButtonsConnected(Boolean(esploader));
    }
  });
}
