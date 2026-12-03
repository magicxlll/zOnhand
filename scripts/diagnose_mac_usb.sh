#!/usr/bin/env bash
# Read-only USB & toolchain diagnostic helper for Metalio E-Ink 4 Plus (ESP32-S31) on macOS (M4 / Apple Silicon).
# Safe: performs zero writes to disk, NVS, flash, or serial ports.

set -u

ok()   { printf "[OK]   %s\n" "$1"; }
warn() { printf "[WARN] %s\n" "$1"; }
info() { printf "[INFO] %s\n" "$1"; }

printf "============================================================\n"
printf " zOnhand / Metalio E-Ink 4 Plus — Mac USB Diagnostic\n"
printf "============================================================\n\n"

# 1. Host architecture & OS
os_name="$(uname -s 2>/dev/null || echo unknown)"
arch_name="$(uname -m 2>/dev/null || echo unknown)"
if [ "$os_name" = "Darwin" ]; then
    mac_ver="$(sw_vers -productVersion 2>/dev/null || echo unknown)"
    cpu_brand="$(sysctl -n machdep.cpu.brand_string 2>/dev/null || echo "Apple Silicon")"
    info "Host: macOS $mac_ver ($arch_name) — $cpu_brand"
else
    warn "Host is $os_name ($arch_name); this script is tailored for macOS M4/Apple Silicon."
fi
printf "\n"

# 2. Check USB devices via system_profiler (read-only)
usb_found=0
if command -v system_profiler >/dev/null 2>&1; then
    usb_dump="$(system_profiler SPUSBDataType 2>/dev/null || true)"
    esp_matches="$(printf "%s\n" "$usb_dump" | grep -E -i -C 3 "303a|Espressif|USB JTAG|Metalio|dpReader" || true)"
    if [ -n "$esp_matches" ]; then
        ok "Detected Espressif / Metalio USB device in system_profiler:"
        printf "%s\n" "$esp_matches" | sed 's/^/       /'
        usb_found=1
    else
        warn "No Espressif (VID 0x303a) / Metalio USB device found in SPUSBDataType."
    fi
else
    warn "system_profiler not available on this host."
fi
printf "\n"

# 3. Check serial device nodes (/dev/cu.usbmodem* / /dev/cu.usbserial*)
serial_found=0
shopt -s nullglob 2>/dev/null || true
modem_ports=(/dev/cu.usbmodem* /dev/cu.usbserial*)
shopt -u nullglob 2>/dev/null || true

if [ "${#modem_ports[@]}" -gt 0 ]; then
    ok "Serial port(s) available:"
    for p in "${modem_ports[@]}"; do
        printf "       - %s\n" "$p"
    done
    serial_found=1
else
    warn "No /dev/cu.usbmodem* or /dev/cu.usbserial* device found."
fi
printf "\n"

# 4. Check esptool >= 5.6 across ESP-IDF python envs and system python3
esptool_ok=0
check_python_esptool() {
    local py_bin="$1"
    [ -x "$py_bin" ] || return 1
    local ver
    ver="$("$py_bin" -c 'import esptool; print(esptool.__version__)' 2>/dev/null || true)"
    if [ -n "$ver" ]; then
        local major minor
        major="$(printf "%s" "$ver" | cut -d. -f1)"
        minor="$(printf "%s" "$ver" | cut -d. -f2)"
        if [ "${major:-0}" -gt 5 ] || { [ "${major:-0}" -eq 5 ] && [ "${minor:-0}" -ge 6 ]; }; then
            ok "esptool $ver (>= 5.6) found in: $py_bin"
            esptool_ok=1
        else
            warn "esptool $ver (< 5.6, too old for ESP32-S31) found in: $py_bin"
        fi
        return 0
    fi
    return 1
}

if [ -d "$HOME/.espressif/python_env" ]; then
    for py_candidate in "$HOME"/.espressif/python_env/*/bin/python; do
        check_python_esptool "$py_candidate" || true
    done
fi

if command -v python3 >/dev/null 2>&1; then
    sys_py="$(command -v python3)"
    if ! check_python_esptool "$sys_py"; then
        info "System python3 ($sys_py) does not have esptool installed."
    fi
else
    info "python3 not found in PATH."
fi

if [ "$esptool_ok" -eq 0 ]; then
    warn "No esptool >= 5.6 detected (required only if flashing via CLI; Web Serial Chrome/Edge works without local esptool)."
    info "To install for CLI flashing: python3 -m pip install \"esptool==5.6.0\""
fi
printf "\n"

# 5. Check Web Serial capable browsers (Chrome / Edge / Brave)
browser_ok=0
for app_path in \
    "/Applications/Google Chrome.app" \
    "/Applications/Microsoft Edge.app" \
    "/Applications/Brave Browser.app"; do
    if [ -d "$app_path" ]; then
        ok "Web Serial browser found: $app_path"
        browser_ok=1
    fi
done
if [ "$browser_ok" -eq 0 ]; then
    warn "Neither Google Chrome, Microsoft Edge, nor Brave found in /Applications (Safari does not support Web Serial)."
fi
printf "\n"

# 6. Tailored Mac M4 remediation
printf "============================================================\n"
printf " Recommended Next Steps for Mac M4\n"
printf "============================================================\n"
if [ "$usb_found" -eq 1 ] && [ "$serial_found" -eq 1 ]; then
    ok "USB + Serial port ready! You can flash via:"
    printf "  1) Chrome/Edge Web Serial (firmware/zonhand-os/web/index.html)\n"
    printf "  2) CLI with: --chip esp32s31 --baud 115200 --no-stub\n"
    printf "  Tip: If your device already runs dpReader31, Zero-USB SD/Wi-Fi OTA is still the safest option.\n"
else
    printf "Device not yet detected in Serial/BOOT mode. Follow these steps:\n\n"
    printf "  [Option A — Recommended, 0 USB cables needed if running dpReader31]\n"
    printf "    1. Copy zOnhand_metalio47_firmware.bin (< 5 MiB) to microSD root\n"
    printf "       (or upload via Wi-Fi at http://dpreader.local).\n"
    printf "    2. Open the 'Tệp' tab on the e-reader and tap the .bin twice to install\n"
    printf "       with full bootloader rollback protection.\n\n"
    printf "  [Option B — Fix USB on Mac M4]\n"
    printf "    1. Avoid direct USB-C to USB-C cables (many S31 boards miss 5.1k CC1/CC2\n"
    printf "       pull-down resistors required by Mac M4 USB-C PD).\n"
    printf "       Use a USB-C->USB-A Hub/Adapter + a USB-A->USB-C DATA cable.\n"
    printf "    2. Put Metalio into BOOT/Download mode (GPIO36 USJ route):\n"
    printf "       - On dpReader31: Cài đặt -> Nạp ROM (BOOT) -> Mở cổng nạp ROM.\n"
    printf "       - Hardware fallback: hold AI (GPIO61) + Power for 3-5s, then release.\n"
    printf "    3. If macOS pops up 'Allow accessories to connect', click Allow.\n"
    printf "    4. Re-run: bash scripts/diagnose_mac_usb.sh\n"
fi
printf "\n"
exit 0
