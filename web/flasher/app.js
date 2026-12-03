import { ESPLoader, Transport } from "./esptool-bundle.js";

const FLASH_16MB_BYTES = 16 * 1024 * 1024;
const OTA_0_MAX_BYTES = 5 * 1024 * 1024;
const OTADATA_OFFSET = 0xd000;
const OTADATA_SIZE = 0x2000;
const APP_DEFAULT_OFFSET = 0x10000;

const DEFAULT_MANIFEST = {
  version: "2.0.0-zn",
  notes: "zOnhand OS v1.0 — Bản phát hành cho Metalio E-Ink 4.7 Plus (ESP32-S31).",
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

const viewTabs = document.querySelectorAll(".view-tab");
const sectionZeroUsb = document.getElementById("section-zero-usb");
const sectionUsbSerial = document.getElementById("section-usb-serial");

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

const baudRateSelect = document.getElementById("baud-rate");
const connectBtn = document.getElementById("connect-btn");
const disconnectBtn = document.getElementById("disconnect-btn");
const backupBtn = document.getElementById("backup-btn");
const backupVerifiedPill = document.getElementById("backup-verified-pill");
const restoreFileInput = document.getElementById("restore-file-input");
const restoreBtn = document.getElementById("restore-btn");

const modeCards = document.querySelectorAll(".mode-card");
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

// Runtime state
let device = null;
let transport = null;
let esploader = null;
let isBusy = false;
let hasSessionBackup = false;
let manifestData = structuredClone(DEFAULT_MANIFEST);

// Terminal logger compatible with esptool-js
const terminal = {
  clean() {
    terminalEl.textContent = "";
  },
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
  const mins = Math.floor(rounded / 60);
  const secs = rounded % 60;
  return `${mins}m${String(secs).padStart(2, "0")}s`;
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
  const speedKB = (bytesPerSec / 1024).toFixed(1);
  const etaSec = bytesPerSec > 0 ? (safeTotal - written) / bytesPerSec : -1;

  progressLabel.textContent = labelText;
  progressPercent.textContent = `${pct}%`;
  progressBarFill.classList.remove("is-done", "is-error");
  progressBarFill.style.width = `${pct}%`;
  svgProgFill.setAttribute("width", String(Math.round((80 * pct) / 100)));
  progressBytes.textContent = `${formatBytesMB(written)} / ${formatBytesMB(safeTotal)} MB`;
  progressSpeed.textContent = `${speedKB} KB/s · ETA ${formatEta(etaSec)}`;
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
// Theme, Tabs, and Mac M4 Drawer
// ============================================================================

function applyTheme(theme) {
  const normalized = theme === "light" ? "light" : "dark";
  document.documentElement.setAttribute("data-theme", normalized);
  themeToggleLabel.textContent = normalized === "dark" ? "Giấy Báo Sáng" : "Mực Đêm Tối";
  try {
    localStorage.setItem("zonhand_flasher_theme", normalized);
  } catch (_) {}
}

applyTheme((() => {
  try {
    return localStorage.getItem("zonhand_flasher_theme") || "dark";
  } catch (_) {
    return "dark";
  }
})());

themeToggleBtn.addEventListener("click", () => {
  const current = document.documentElement.getAttribute("data-theme");
  applyTheme(current === "dark" ? "light" : "dark");
});

viewTabs.forEach((tab) => {
  tab.addEventListener("click", () => {
    viewTabs.forEach((t) => t.classList.remove("active"));
    tab.classList.add("active");
    const view = tab.dataset.view;
    if (view === "zero-usb") {
      sectionZeroUsb.style.display = "";
      sectionUsbSerial.style.display = "none";
    } else if (view === "usb-serial") {
      sectionZeroUsb.style.display = "none";
      sectionUsbSerial.style.display = "";
    } else {
      sectionZeroUsb.style.display = "";
      sectionUsbSerial.style.display = "";
    }
  });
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
// Web Serial Capability Check
// ============================================================================

if ("serial" in navigator) {
  browserStatusPill.className = "status-pill status-ok";
  browserStatusText.textContent = "Web Serial sẵn sàng";
} else {
  browserStatusPill.className = "status-pill status-error";
  browserStatusText.textContent = "Trình duyệt không hỗ trợ Web Serial";
  browserWarningBanner.style.display = "flex";
  connectBtn.disabled = true;
}

// ============================================================================
// Manifest Loading & Zero-USB Card Hydration
// ============================================================================

function normalizeManifest(raw) {
  if (!raw || typeof raw !== "object") return structuredClone(DEFAULT_MANIFEST);
  if (raw.artifacts && typeof raw.artifacts === "object") {
    return {
      ...DEFAULT_MANIFEST,
      ...raw,
      artifacts: {
        ...DEFAULT_MANIFEST.artifacts,
        ...raw.artifacts
      }
    };
  }
  // Support flat update manifest schema (e.g. metalio-s31-update.json)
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
      if (res.ok) {
        loaded = await res.json();
        sourceUrl = url;
        break;
      }
    } catch (_) {}
  }

  manifestData = normalizeManifest(loaded);
  const appArt = manifestData.artifacts.app;
  const appPath = appArt.path || `./releases/${appArt.file}`;
  const sizeLabel = appArt.size > 0 ? `${formatBytesMB(appArt.size)} MB (${appArt.size.toLocaleString()} B)` : "Chưa gắn kích thước (< 5 MiB)";

  manifestVersionBadge.textContent = `v${manifestData.version}`;
  zeroUsbFilename.textContent = appArt.file;
  zeroUsbSizeVer.textContent = `v${manifestData.version} · ${sizeLabel}`;
  zeroUsbNotes.textContent = manifestData.notes || "Bản phát hành zOnhand OS cho Metalio 4.7 Plus.";
  zeroUsbDownloadBtn.href = appPath;
  zeroUsbDownloadBtn.setAttribute("download", appArt.file);

  if (appArt.sha256 && /^[a-f0-9]{64}$/i.test(appArt.sha256)) {
    manifestShaEl.textContent = appArt.sha256.toLowerCase();
  } else {
    manifestShaEl.textContent = "Template manifest chưa có SHA-256 cố định (sẽ tự tính SHA-256 khi nạp tệp).";
  }

  const available = await checkArtifactExists(appPath);
  if (available) {
    releaseAvailabilityHint.textContent = `Nguồn manifest: ${sourceUrl} · Sẵn sàng tải xuống trực tiếp.`;
  } else {
    releaseAvailabilityHint.textContent = `Nguồn manifest: ${sourceUrl} · Lưu ý: Đặt file phát hành vào web/flasher/releases/ để bật tải trực tiếp (hoặc dùng Chế độ 3 nạp file .bin cục bộ).`;
  }
}

loadManifest();

copyShaBtn.addEventListener("click", async () => {
  const sha = manifestData.artifacts?.app?.sha256;
  const textToCopy = sha && /^[a-f0-9]{64}$/i.test(sha) ? sha : manifestShaEl.textContent;
  try {
    await navigator.clipboard.writeText(textToCopy);
    copyShaBtn.textContent = "Đã sao chép";
    setTimeout(() => { copyShaBtn.textContent = "Sao chép SHA-256"; }, 1600);
  } catch (_) {}
});

// ============================================================================
// Mode Cards & Terminal Controls
// ============================================================================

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
    if (input) {
      input.checked = true;
      syncModeCardsUI();
    }
  });
});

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
// Connect / Chip Verification / Disconnect
// ============================================================================

function parseConnectionSelection() {
  const val = baudRateSelect.value;
  if (val === "115200-nostub") {
    return { baudrate: 115200, noStub: true };
  }
  return { baudrate: parseInt(val, 10) || 460800, noStub: false };
}

function updateActionButtonsConnected(connected) {
  connectBtn.style.display = connected ? "none" : "inline-flex";
  disconnectBtn.style.display = connected ? "inline-flex" : "none";
  flashBtn.disabled = !connected || isBusy;
  backupBtn.disabled = !connected || isBusy;
  restoreBtn.disabled = !connected || isBusy || !restoreFileInput.files?.length;
  baudRateSelect.disabled = connected || isBusy;
}

async function disconnectDevice(quiet = false) {
  try {
    if (transport) {
      await transport.disconnect();
    }
  } catch (err) {
    console.warn("Lỗi ngắt kết nối:", err);
  } finally {
    device = null;
    transport = null;
    esploader = null;
    isBusy = false;
    chipNameEl.textContent = "—";
    macAddrEl.textContent = "—";
    connModeText.textContent = "—";
    setDeviceVisualState("disconnected", "CHỜ USB", "ESP32-S31", "Chưa kết nối", "state-idle");
    updateActionButtonsConnected(false);
    if (!quiet) terminal.writeLine("[*] Đã ngắt kết nối thiết bị.");
  }
}

connectBtn.addEventListener("click", async () => {
  if (isBusy) return;
  try {
    terminal.clean();
    const { baudrate, noStub } = parseConnectionSelection();
    terminal.writeLine("[*] Đang mở hộp thoại chọn cổng Web Serial...");
    device = await navigator.serial.requestPort({});
    terminal.writeLine("[+] Đã chọn cổng USB Serial.");

    setDeviceVisualState("busy", "ĐANG ĐỒNG BỘ", `${baudrate} baud`, "Đang đồng bộ...", "state-busy");
    transport = new Transport(device, true);
    esploader = new ESPLoader({
      transport,
      baudrate,
      terminal,
      romBaudrate: 115200
    });

    let chipName = "";
    if (noStub) {
      terminal.writeLine("[*] Chế độ an toàn --no-stub: kết nối trực tiếp ROM Bootloader ở 115200 baud...");
      await esploader.detectChip("default_reset");
      if (!esploader.chip) {
        throw new Error("Không nhận diện được chip qua ROM Bootloader.");
      }
      chipName = esploader.chip.getChipDescription
        ? await esploader.chip.getChipDescription(esploader)
        : esploader.chip.CHIP_NAME;
    } else {
      terminal.writeLine(`[*] Đang đồng bộ Bootloader & nạp Stub ESP32-S31 (${baudrate} baud)...`);
      chipName = await esploader.main();
    }

    const normalizedChip = String(chipName || esploader.chip?.CHIP_NAME || "").toUpperCase();
    terminal.writeLine(`[+] Chip phát hiện: ${chipName}`);

    // Strict ESP32-S31 guard: refuse to flash any other chip
    if (!normalizedChip.includes("ESP32-S31")) {
      terminal.writeLine(`[!] TỪ CHỐI AN TOÀN: Phát hiện chip "${chipName || "Unknown"}", không phải ESP32-S31 (Metalio 4.7 Plus)!`);
      setDeviceVisualState("error", "SAI CHIP!", normalizedChip || "UNKNOWN", "Từ chối chip lạ", "state-err");
      await disconnectDevice(true);
      alert(`Từ chối kết nối an toàn!\n\nThiết bị phát hiện là "${chipName || "Không xác định"}", không phải ESP32-S31 của Metalio E-Ink 4.7 Plus.`);
      return;
    }

    let mac = "Không xác định";
    try {
      mac = await esploader.chip.readMac(esploader);
    } catch (e) {
      terminal.writeLine(`[!] Không đọc được địa chỉ MAC: ${e.message || e}`);
    }

    chipNameEl.textContent = chipName || "ESP32-S31";
    macAddrEl.textContent = mac;
    connModeText.textContent = esploader.IS_STUB ? `Stub · ${baudrate} baud` : "ROM --no-stub · 115200";
    setDeviceVisualState("connected", "SẴN SÀNG", mac, "Đã kết nối ✓", "state-ok");
    updateActionButtonsConnected(true);
    progressStatus.textContent = "Đã xác thực ESP32-S31. Sẵn sàng sao lưu hoặc nạp firmware.";
  } catch (error) {
    terminal.writeLine(`[!] Lỗi kết nối: ${error.message || error}`);
    await disconnectDevice(true);
    alert(
      `Không thể kết nối với Metalio 4.7 Plus: ${error.message || error}\n\n` +
      "Gợi ý trên Mac M4:\n" +
      "• Dùng Hub USB-C → USB-A + cáp USB-A → USB-C (tránh cắm thẳng C-to-C).\n" +
      "• Vào Cài đặt → Nạp ROM (BOOT) → Mở cổng nạp ROM (hoặc giữ AI + Nguồn 3–5 giây)."
    );
  }
});

disconnectBtn.addEventListener("click", async () => {
  if (isBusy) {
    if (!confirm("Đang thực hiện đọc/ghi Flash. Bạn có chắc muốn ngắt kết nối không?")) return;
  }
  await disconnectDevice();
});

// ============================================================================
// Client-Side SHA-256 & Binary Helpers
// ============================================================================

async function computeSha256Hex(data) {
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  const hashBuffer = await crypto.subtle.digest("SHA-256", bytes);
  return Array.from(new Uint8Array(hashBuffer))
    .map((b) => b.toString(16).padStart(2, "0"))
    .join("");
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
      setVerifyBoxState(
        "fail",
        "SAI LỆCH SHA-256!",
        `<strong>${label}</strong> không khớp manifest.<br>Kỳ vọng: <code>${cleanExpected}</code><br>Thực tế: <code>${actualSha}</code>`
      );
      throw new Error(`Kiểm chứng SHA-256 thất bại cho ${label}! Đã hủy ghi Flash để bảo vệ thiết bị.`);
    }
    setVerifyBoxState(
      "ok",
      "Khớp SHA-256 ✓",
      `<strong>${label}</strong> đã khớp 100% trước khi ghi:<br><code>${actualSha}</code>`
    );
  } else {
    setVerifyBoxState(
      "ok",
      "Đã tính SHA-256",
      `Manifest chưa khóa mã băm cho <strong>${label}</strong>. SHA-256 thực tế:<br><code>${actualSha}</code>`
    );
  }
  return actualSha;
}

async function fetchReleaseBinary(path, fileLabel) {
  terminal.writeLine(`[*] Đang tải ${fileLabel} từ ${path}...`);
  const res = await fetch(`${path}?t=${Date.now()}`, { cache: "no-store" });
  if (!res.ok) {
    throw new Error(
      `Không tìm thấy "${path}" (HTTP ${res.status}). Hãy đặt tệp phát hành vào web/flasher/releases/ hoặc dùng Chế độ 3 để chọn file .bin cục bộ.`
    );
  }
  return new Uint8Array(await res.arrayBuffer());
}

function assertValidEsp32AppImage(bytes, fileLabel) {
  if (!bytes || bytes.length < 256) {
    throw new Error(`Tệp ${fileLabel} quá nhỏ hoặc rỗng.`);
  }
  if (bytes[0] !== 0xe9) {
    throw new Error(`Tệp ${fileLabel} không có ESP image magic byte 0xE9 (đọc được 0x${bytes[0].toString(16)}).`);
  }
  if (bytes.length > OTA_0_MAX_BYTES) {
    throw new Error(`Tệp ${fileLabel} (${bytes.length.toLocaleString()} bytes) vượt quá giới hạn 5 MiB của phân vùng ota_0!`);
  }
}

// ============================================================================
// Critical S31 Reset Pulse & Port Release (Verified dpReader31 Fix)
// ============================================================================

async function resetIntoApp() {
  // DTR high = IO0 high so the chip boots into application instead of download mode.
  try {
    await transport.setDTR(false);
  } catch (e) {
    console.warn("Không đặt được DTR:", e);
  }

  // Assert RTS (EN low) for 200ms, release, then wait 800ms for USB-Serial/JTAG re-enumeration.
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
  } catch (e) {
    console.warn("Fallback reset failed:", e);
    return false;
  }
}

async function releasePortAfterFlash() {
  await disconnectDevice(true);
  terminal.writeLine("[*] Đã nhả cổng USB để thiết bị khởi động lại.");
}

// ============================================================================
// 16 MB Full ROM Backup & Restore from Backup (.bin @ 0x0)
// ============================================================================

function makeBackupFilename() {
  const now = new Date();
  const yyyy = now.getFullYear();
  const mm = String(now.getMonth() + 1).padStart(2, "0");
  const dd = String(now.getDate()).padStart(2, "0");
  const hh = String(now.getHours()).padStart(2, "0");
  const min = String(now.getMinutes()).padStart(2, "0");
  return `metalio4p-backup-${yyyy}${mm}${dd}-${hh}${min}.bin`;
}

function triggerBinaryDownload(uint8Data, filename) {
  const blob = new Blob([uint8Data], { type: "application/octet-stream" });
  const url = URL.createObjectURL(blob);
  const a = document.createElement("a");
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}

backupBtn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;
  if (!esploader.IS_STUB) {
    alert("Chức năng Sao Lưu 16 MB yêu cầu chế độ Stub (460,800 hoặc 115,200 Stub). Hãy ngắt kết nối và chọn chế độ Stub để sao lưu.");
    return;
  }

  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    setDeviceVisualState("busy", "SAO LƯU 16MB", "Đang đọc ROM...", "Đang sao lưu 16 MB...", "state-busy");
    terminal.writeLine("=======================================================");
    terminal.writeLine("[*] Bắt đầu đọc toàn bộ 16 MB Flash (0x000000 -> 0x1000000)...");
    progressStatus.textContent = "Đang đọc 16 MB ROM từ ESP32-S31. Không rút cáp USB...";

    const startTime = Date.now();
    const dump = await esploader.readFlash(0, FLASH_16MB_BYTES, (_packet, readBytes, totalBytes) => {
      updateProgress(readBytes, totalBytes, startTime, "Đang sao lưu 16 MB ROM");
    });

    const sha256 = await computeSha256Hex(dump);
    const filename = makeBackupFilename();
    terminal.writeLine(`[+] Đọc hoàn tất ${dump.length.toLocaleString()} bytes.`);
    terminal.writeLine(`[SHA256] ${filename}: ${sha256}`);
    triggerBinaryDownload(dump, filename);

    hasSessionBackup = true;
    backupVerifiedPill.style.display = "block";
    setProgressComplete("Sao lưu 16 MB hoàn tất", `Đã tải xuống ${filename}`);
    setDeviceVisualState("connected", "SẴN SÀNG", macAddrEl.textContent, "Đã kết nối ✓", "state-ok");
  } catch (err) {
    terminal.writeLine(`[!] Lỗi sao lưu 16 MB: ${err.message || err}`);
    setProgressError("Sao lưu thất bại", `Lỗi: ${err.message || err}`);
    setDeviceVisualState("connected", "LỖI ĐỌC", macAddrEl.textContent, "Đã kết nối (lỗi đọc)", "state-err");
    alert(`Sao lưu 16 MB thất bại: ${err.message || err}`);
  } finally {
    isBusy = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});

// Unified multi-segment flash writer with smooth cumulative progress
async function writeFlashSegments(segments, actionLabel) {
  const totalBytes = segments.reduce((sum, seg) => sum + seg.data.length, 0);
  const startOffsets = [];
  let acc = 0;
  for (const seg of segments) {
    startOffsets.push(acc);
    acc += seg.data.length;
  }

  const startTime = Date.now();
  await esploader.writeFlash({
    fileArray: segments,
    flashSize: "keep",
    eraseAll: false,
    compress: Boolean(esploader.IS_STUB),
    reportProgress: (fileIndex, written, _fileTotal) => {
      const base = startOffsets[fileIndex] || 0;
      const overallWritten = Math.min(totalBytes, base + written);
      updateProgress(overallWritten, totalBytes, startTime, actionLabel);
    }
  });
}

restoreBtn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;
  const file = restoreFileInput.files?.[0];
  if (!file) {
    alert("Vui lòng chọn tệp backup .bin trước!");
    return;
  }
  if (file.size === 0 || file.size > FLASH_16MB_BYTES) {
    alert(`Kích thước tệp không hợp lệ (${file.size.toLocaleString()} bytes). Tệp backup tối đa 16 MB.`);
    return;
  }

  try {
    const buffer = new Uint8Array(await file.arrayBuffer());
    const sha = await computeSha256Hex(buffer);
    const sizeWarning = buffer.length !== FLASH_16MB_BYTES
      ? `\nLƯU Ý: Tệp có kích thước ${formatBytesMB(buffer.length)} MB (khác 16.00 MB chuẩn).`
      : "";

    const ok = confirm(
      `Xác nhận KHÔI PHỤC toàn bộ Flash từ offset 0x0?\n\n` +
      `• Tệp: ${file.name}\n` +
      `• Dung lượng: ${buffer.length.toLocaleString()} bytes\n` +
      `• SHA-256: ${sha}${sizeWarning}\n\n` +
      `Thao tác này ghi đè toàn bộ nội dung Flash hiện tại.`
    );
    if (!ok) return;

    isBusy = true;
    updateActionButtonsConnected(true);
    setDeviceVisualState("busy", "KHÔI PHỤC 0x0", file.name.slice(0, 16), "Đang khôi phục...", "state-busy");
    terminal.writeLine("=======================================================");
    terminal.writeLine(`[*] Khôi phục từ backup: ${file.name} @ 0x0`);
    terminal.writeLine(`[SHA256] ${sha}`);
    progressStatus.textContent = `Đang ghi ${file.name} vào địa chỉ 0x0...`;

    await writeFlashSegments([{ data: buffer, address: 0x0 }], "Đang khôi phục Backup");

    terminal.writeLine("[+] Khôi phục 0x0 hoàn tất! Đang gửi xung reset EN...");
    setProgressComplete("Khôi phục hoàn tất", "Đã khôi phục xong. Thiết bị đang khởi động lại...");
    const resetOk = await resetIntoApp();
    await releasePortAfterFlash();

    alert(
      resetOk
        ? "Khôi phục từ file Backup thành công! Thiết bị đang khởi động lại."
        : "Khôi phục hoàn tất! Hãy rút cáp USB và giữ Nguồn ~3s để khởi động lại."
    );
  } catch (err) {
    terminal.writeLine(`[!] Lỗi khôi phục: ${err.message || err}`);
    setProgressError("Khôi phục thất bại", `Lỗi: ${err.message || err}`);
    alert(`Khôi phục thất bại: ${err.message || err}`);
  } finally {
    isBusy = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});

// ============================================================================
// Main 3-Mode Firmware Flashing Flow
// ============================================================================

flashBtn.addEventListener("click", async () => {
  if (!esploader || isBusy) return;

  try {
    isBusy = true;
    updateActionButtonsConnected(true);
    setDeviceVisualState("busy", "CHUẨN BỊ...", "Kiểm tra SHA-256", "Đang chuẩn bị...", "state-busy");
    progressStatus.textContent = "Đang tải và xác thực SHA-256 trước khi ghi...";
    terminal.writeLine("=======================================================");

    const fileArray = [];
    const artifacts = manifestData.artifacts;

    if (radioApp.checked) {
      const appArt = artifacts.app;
      const appPath = appArt.path || `./releases/${appArt.file}`;
      const appBytes = await fetchReleaseBinary(appPath, appArt.file);
      await verifyBufferWithManifest(appArt.file, appBytes, appArt.sha256);
      assertValidEsp32AppImage(appBytes, appArt.file);

      fileArray.push({ data: appBytes, address: APP_DEFAULT_OFFSET });
      // Clear otadata (8 KB 0xFF at 0xD000) so bootloader boots freshly flashed ota_0
      fileArray.push({ data: new Uint8Array(OTADATA_SIZE).fill(0xff), address: OTADATA_OFFSET });
      terminal.writeLine("[*] Chế độ 1 (Giữ dữ liệu & VCOM): nạp App @ 0x10000 + ota_clear (8KB 0xFF) @ 0xD000.");
    } else if (radioFull.checked) {
      const backupNote = hasSessionBackup
        ? "✓ Bạn đã sao lưu 16 MB trong phiên này."
        : "⚠ Bạn CHƯA sao lưu 16 MB trong phiên này! Nên bấm 'Sao Lưu 16 MB Toàn Bộ ROM' trước.";
      const confirmed = confirm(
        `CẢNH BÁO — NẠP TOÀN DIỆN (CÀI MỚI / CỨU MÁY)\n\n` +
        `${backupNote}\n\n` +
        `Chế độ này sẽ ghi đè Bootloader, Bảng phân vùng và OTA Data.\n` +
        `Bạn có chắc chắn muốn tiếp tục?`
      );
      if (!confirmed) {
        terminal.writeLine("[*] Người dùng đã hủy Nạp Toàn Diện.");
        setDeviceVisualState("connected", "SẴN SÀNG", macAddrEl.textContent, "Đã kết nối ✓", "state-ok");
        progressStatus.textContent = "Đã hủy thao tác.";
        return;
      }

      if (fullVariantSplit.checked) {
        const specs = [
          { art: artifacts.bootloader, addr: 0x2000, fallback: "bootloader.bin" },
          { art: artifacts.partitions, addr: 0x8000, fallback: "partitions.bin" },
          { art: artifacts.ota_data_initial, addr: 0xd000, fallback: "ota_data_initial.bin" },
          { art: artifacts.app, addr: 0x10000, fallback: "zOnhand_metalio47_firmware.bin", isApp: true }
        ];
        for (const item of specs) {
          const fname = item.art?.file || item.fallback;
          const fpath = item.art?.path || `./releases/${fname}`;
          const bytes = await fetchReleaseBinary(fpath, fname);
          await verifyBufferWithManifest(fname, bytes, item.art?.sha256 || "");
          if (item.isApp) assertValidEsp32AppImage(bytes, fname);
          fileArray.push({ data: bytes, address: item.addr });
        }
        terminal.writeLine("[*] Chế độ 2 (4 tệp chuẩn): 0x2000 + 0x8000 + 0xD000 + 0x10000.");
      } else {
        const fullArt = artifacts.full;
        const fullPath = fullArt.path || `./releases/${fullArt.file}`;
        const fullBytes = await fetchReleaseBinary(fullPath, fullArt.file);
        await verifyBufferWithManifest(fullArt.file, fullBytes, fullArt.sha256);
        if (fullBytes.length > FLASH_16MB_BYTES) {
          throw new Error("Tệp Full Flash vượt quá dung lượng 16 MB.");
        }
        fileArray.push({ data: fullBytes, address: 0x0 });
        terminal.writeLine(`[*] Chế độ 2 (Ảnh gộp đơn): ${fullArt.file} @ 0x0.`);
      }
    } else if (radioCustom.checked) {
      const file = customFileInput.files?.[0];
      if (!file) {
        alert("Vui lòng chọn một tệp .bin từ máy tính ở mục Chế độ 3!");
        setDeviceVisualState("connected", "SẴN SÀNG", macAddrEl.textContent, "Đã kết nối ✓", "state-ok");
        return;
      }
      const rawOffset = (customOffsetInput.value || "").trim();
      if (!/^(0x)?[0-9a-fA-F]+$/.test(rawOffset)) {
        throw new Error(`Địa chỉ Offset không hợp lệ: "${rawOffset}". Ví dụ hợp lệ: 0x10000`);
      }
      const offset = parseInt(rawOffset, 16);
      if (!Number.isFinite(offset) || offset < 0 || offset >= FLASH_16MB_BYTES) {
        throw new Error(`Địa chỉ Offset nằm ngoài phạm vi 16 MB: 0x${offset.toString(16)}`);
      }

      const customBytes = new Uint8Array(await file.arrayBuffer());
      await verifyBufferWithManifest(file.name, customBytes, "");
      fileArray.push({ data: customBytes, address: offset });

      if (offset === APP_DEFAULT_OFFSET && customClearOtaCheckbox.checked) {
        fileArray.push({ data: new Uint8Array(OTADATA_SIZE).fill(0xff), address: OTADATA_OFFSET });
        terminal.writeLine("[*] Đã tự động thêm 8KB 0xFF vào 0xD000 để khởi động ota_0.");
      }
      terminal.writeLine(`[*] Chế độ 3 (Tùy chọn): ${file.name} @ 0x${offset.toString(16).toUpperCase()}`);
    }

    setDeviceVisualState("busy", "ĐANG NẠP", "Không rút cáp", "Đang ghi Flash...", "state-busy");
    progressStatus.textContent = "Đang ghi dữ liệu vào Flash ESP32-S31...";

    await writeFlashSegments(fileArray, "Đang nạp Firmware");

    terminal.writeLine("=======================================================");
    terminal.writeLine("[+] NẠP FIRMWARE THÀNH CÔNG!");
    terminal.writeLine("[*] Đang phát xung reset S31 (DTR=false, RTS 200ms EN pulse)...");
    setProgressComplete("Nạp hoàn tất 100%", "Đã ghi xong. Đang khởi động lại Metalio 4.7 Plus...");

    let resetOk = false;
    try {
      resetOk = await resetIntoApp();
      if (resetOk) terminal.writeLine("[+] Đã phát xung reset thành công.");
    } catch (e) {
      terminal.writeLine(`[!] Không tự reset được: ${e.message || e}`);
    }

    await releasePortAfterFlash();

    alert(
      resetOk
        ? "Nạp firmware thành công!\nMetalio 4.7 Plus đang tự động khởi động lại vào zOnhand OS."
        : "Nạp firmware thành công!\nHãy rút cáp USB và nhấn giữ nút Nguồn ~3 giây để khởi động lại."
    );
  } catch (err) {
    terminal.writeLine(`[!] LỖI NẠP FIRMWARE: ${err.message || err}`);
    setProgressError("Nạp thất bại", `Lỗi: ${err.message || err}`);
    if (esploader) {
      setDeviceVisualState("connected", "LỖI NẠP", macAddrEl.textContent, "Đã kết nối (có lỗi)", "state-err");
    }
    alert(`Nạp firmware thất bại:\n${err.message || err}`);
  } finally {
    isBusy = false;
    updateActionButtonsConnected(Boolean(esploader));
  }
});
