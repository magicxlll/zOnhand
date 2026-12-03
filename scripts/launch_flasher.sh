#!/usr/bin/env bash
# Launch or smoke-check the zOnhand OS Web Flasher (web/flasher/).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
FLASHER_DIR="$REPO_ROOT/web/flasher"

if [ ! -d "$FLASHER_DIR" ] || [ ! -f "$FLASHER_DIR/index.html" ]; then
    echo "[ERROR] Flasher directory not found: $FLASHER_DIR" >&2
    exit 1
fi

if ! command -v python3 >/dev/null 2>&1; then
    echo "[ERROR] python3 is required to serve web/flasher/ locally." >&2
    exit 1
fi

pick_ephemeral_port() {
    python3 -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1]); s.close()'
}

port_is_open() {
    local port="$1"
    python3 -c "import socket, sys; s = socket.socket(); s.settimeout(0.4); rc = s.connect_ex(('127.0.0.1', int('$port'))); s.close(); sys.exit(0 if rc == 0 else 1)"
}

wait_for_server() {
    local port="$1"
    local attempts=0
    while [ "$attempts" -lt 40 ]; do
        if port_is_open "$port"; then
            return 0
        fi
        sleep 0.1
        attempts=$((attempts + 1))
    done
    return 1
}

SERVER_PID=""
cleanup() {
    if [ -n "${SERVER_PID:-}" ]; then
        kill "$SERVER_PID" 2>/dev/null || true
        wait "$SERVER_PID" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

if [ "${1:-}" = "--check" ]; then
    PORT="$(pick_ephemeral_port)"
    (
        cd "$FLASHER_DIR"
        exec python3 -m http.server "$PORT" --bind 127.0.0.1 >/dev/null 2>&1
    ) &
    SERVER_PID=$!

    if ! wait_for_server "$PORT"; then
        echo "[ERROR] Local HTTP server failed to start on 127.0.0.1:$PORT" >&2
        exit 1
    fi

    for route in "/" "/app.js" "/style.css" "/esptool-bundle.js" "/manifest.json"; do
        code="$(curl -sS -o /dev/null -w "%{http_code}" "http://127.0.0.1:${PORT}${route}")"
        if [ "$code" != "200" ]; then
            echo "[FAIL] GET http://127.0.0.1:${PORT}${route} -> HTTP $code (expected 200)" >&2
            exit 1
        fi
        echo "[OK]   GET ${route} -> HTTP ${code}"
    done
    echo "[PASS] Web Flasher smoke check succeeded."
    exit 0
fi

PORT="${ZONHAND_FLASHER_PORT:-8765}"
URL="http://127.0.0.1:${PORT}/"

echo "============================================================"
echo "  zOnhand OS · Metalio 4.7 Plus Web Flasher"
echo "============================================================"
echo "  URL: $URL"
echo ""

if port_is_open "$PORT"; then
    echo "[INFO] Port $PORT is already active; opening $URL"
else
    (
        cd "$FLASHER_DIR"
        exec python3 -m http.server "$PORT" --bind 127.0.0.1 >/dev/null 2>&1
    ) &
    SERVER_PID=$!

    if ! wait_for_server "$PORT"; then
        echo "[ERROR] Could not start HTTP server on 127.0.0.1:$PORT" >&2
        exit 1
    fi
    echo "[OK]   Local Web Flasher server running on $URL (PID $SERVER_PID)"
fi

if [ "$(uname -s)" = "Darwin" ]; then
    if [ -d "/Applications/Google Chrome.app" ]; then
        open -a "Google Chrome" "$URL"
    elif [ -d "/Applications/Microsoft Edge.app" ]; then
        open -a "Microsoft Edge" "$URL"
    elif [ -d "/Applications/Brave Browser.app" ]; then
        open -a "Brave Browser" "$URL"
    else
        echo "[WARN] Chrome/Edge/Brave not found; opening default browser (Safari lacks Web Serial)."
        open "$URL"
    fi
elif command -v xdg-open >/dev/null 2>&1; then
    xdg-open "$URL" >/dev/null 2>&1 || true
fi

if [ -n "${SERVER_PID:-}" ]; then
    echo "[INFO] Press Ctrl+C to stop the Web Flasher server."
    wait "$SERVER_PID"
fi
