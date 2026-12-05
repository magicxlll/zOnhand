#!/usr/bin/env bash
# Standalone double-click macOS launcher for zOnhand OS Web Flasher (works both inside repo and inside portable ZIP).
set -euo pipefail

DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"

if ! command -v python3 >/dev/null 2>&1; then
    echo "[ERROR] Cần python3 trên macOS để chạy Web Flasher cục bộ."
    read -r -p "Nhấn Enter để đóng..." _
    exit 1
fi

is_zonhand_alive() {
    local port="$1"
    python3 - "$port" <<'PYEOF'
import sys, urllib.request
port = int(sys.argv[1])
try:
    with urllib.request.urlopen(f"http://127.0.0.1:{port}/manifest.json", timeout=0.45) as resp:
        body = resp.read().decode("utf-8", "ignore")
        sys.exit(0 if "zOnhand OS" in body else 1)
except Exception:
    sys.exit(1)
PYEOF
}

port_is_open() {
    local port="$1"
    python3 -c "import socket, sys; s = socket.socket(); s.settimeout(0.35); rc = s.connect_ex(('127.0.0.1', int('$port'))); s.close(); sys.exit(0 if rc == 0 else 1)"
}

open_browser() {
    local url="$1"
    if [ -d "/Applications/Brave Browser.app" ]; then
        open -a "Brave Browser" "$url"
    elif [ -d "/Applications/Google Chrome.app" ]; then
        open -a "Google Chrome" "$url"
    elif [ -d "/Applications/Microsoft Edge.app" ]; then
        open -a "Microsoft Edge" "$url"
    else
        echo "[WARN] Không thấy Brave/Chrome/Edge; mở trình duyệt mặc định (Safari không hỗ trợ Web Serial)."
        open "$url"
    fi
}

if is_zonhand_alive 8765; then
    URL="http://127.0.0.1:8765/"
    echo "[OK] zOnhand Web Flasher đang chạy sẵn tại $URL"
    open_browser "$URL"
    exit 0
fi

PORT=0
for cand in 8765 8766 8767 8768 8769 8770; do
    if ! port_is_open "$cand"; then
        PORT="$cand"
        break
    fi
done

if [ "$PORT" -eq 0 ]; then
    echo "[ERROR] Không tìm thấy cổng trống từ 8765..8770."
    exit 1
fi

SERVER_PID=""
cleanup() {
    if [ -n "${SERVER_PID:-}" ]; then
        kill "$SERVER_PID" 2>/dev/null || true
        wait "$SERVER_PID" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

(
    cd "$DIR"
    exec python3 -m http.server "$PORT" --bind 127.0.0.1 >/dev/null 2>&1
) &
SERVER_PID=$!

for _ in $(seq 1 40); do
    if port_is_open "$PORT"; then
        break
    fi
    sleep 0.1
done

if ! port_is_open "$PORT"; then
    echo "[ERROR] Không khởi động được máy chủ cục bộ trên 127.0.0.1:$PORT"
    exit 1
fi

URL="http://127.0.0.1:${PORT}/"
echo "================================================================"
echo "  zOnhand OS · 1-Click USB Flasher (Metalio E-Ink 4.7 Plus)"
echo "================================================================"
echo "  URL: $URL"
echo "  Lưu ý Mac M4: dùng Hub USB-C -> USB-A + cáp USB-A -> USB-C."
echo "  Giữ cửa sổ Terminal này mở trong lúc nạp firmware."
echo "================================================================"

open_browser "$URL"
wait "$SERVER_PID"
