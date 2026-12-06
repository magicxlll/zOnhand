#!/usr/bin/env bash
# Launch zOnhand Web Live Simulator (Method 1) for Android Chrome & Desktop testing.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
SIM_DIR="$ROOT/sim/zonhand-sim"
SIM_BIN="$SIM_DIR/zonhand_sim"
WEB_SERVER="$ROOT/web/sim/server.mjs"

PORT="${PORT:-8765}"
USE_TUNNEL=0
RESET_NVS=0
MAC_AUDIO=0
NO_BACKENDS=0
CHECK_MODE=0

while [ $# -gt 0 ]; do
    case "$1" in
        --port|-p)
            PORT="${2:?Missing port after --port}"
            shift 2
            ;;
        --tunnel)
            USE_TUNNEL=1
            shift
            ;;
        --reset)
            RESET_NVS=1
            shift
            ;;
        --mac-audio)
            MAC_AUDIO=1
            shift
            ;;
        --no-backends)
            NO_BACKENDS=1
            shift
            ;;
        --check)
            CHECK_MODE=1
            shift
            ;;
        -h|--help)
            cat <<'EOF'
Usage: bash scripts/run_web_sim.sh [options]
  --port <N>      HTTP/WebSocket port (default: 8765)
  --tunnel        Open public HTTPS Cloudflare Tunnel for 4G/5G Android access
  --reset         Clear simulator NVS state before launching
  --mac-audio     Also play audio on Mac speakers alongside browser Web Audio
  --no-backends   Do not auto-start local Z-Hub (8787) / Ink Space (8788) servers
  --check         Run automated E2E verification suite and exit
EOF
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 1
            ;;
    esac
done

command -v node >/dev/null 2>&1 || { echo "Missing node binary"; exit 1; }

if [ "$CHECK_MODE" -eq 1 ]; then
    make -C "$SIM_DIR" -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"
    exec node "$ROOT/scripts/test_web_sim.mjs"
fi

# Rebuild zonhand_sim cleanly if missing or sources are newer
make -C "$SIM_DIR" -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

if [ "$RESET_NVS" -eq 1 ]; then
    rm -rf "$SIM_DIR/storage/nvs"
    mkdir -p "$SIM_DIR/storage/nvs"
    echo "[WebSim] Cleared simulator NVS state."
fi

TUNNEL_PID=""
SERVER_PID=""
TUNNEL_LOG="/tmp/zonhand_web_sim_tunnel_${PORT}.log"

cleanup() {
    if [ -n "$TUNNEL_PID" ] && kill -0 "$TUNNEL_PID" >/dev/null 2>&1; then
        kill "$TUNNEL_PID" >/dev/null 2>&1 || true
        wait "$TUNNEL_PID" 2>/dev/null || true
    fi
    if [ -n "$SERVER_PID" ] && kill -0 "$SERVER_PID" >/dev/null 2>&1; then
        kill "$SERVER_PID" >/dev/null 2>&1 || true
        wait "$SERVER_PID" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

TUNNEL_URL=""
if [ "$USE_TUNNEL" -eq 1 ]; then
    if ! command -v cloudflared >/dev/null 2>&1; then
        echo "[WebSim] Warning: cloudflared not found; continuing LAN-only." >&2
    else
        rm -f "$TUNNEL_LOG"
        cloudflared tunnel --no-autoupdate --url "http://127.0.0.1:${PORT}" >"$TUNNEL_LOG" 2>&1 &
        TUNNEL_PID=$!
        echo "[WebSim] Starting Cloudflare HTTPS Tunnel..."
        for _ in $(seq 1 40); do
            if grep -qE 'https://[a-zA-Z0-9-]+\.trycloudflare\.com' "$TUNNEL_LOG" 2>/dev/null; then
                TUNNEL_URL="$(grep -oE 'https://[a-zA-Z0-9-]+\.trycloudflare\.com' "$TUNNEL_LOG" | head -n 1)"
                break
            fi
            sleep 0.5
        done
    fi
fi

SERVER_ARGS=(--port "$PORT")
[ "$NO_BACKENDS" -eq 1 ] && SERVER_ARGS+=(--no-backends)
[ "$MAC_AUDIO" -eq 1 ] && SERVER_ARGS+=(--mac-audio)
[ -n "$TUNNEL_URL" ] && SERVER_ARGS+=(--tunnel-url "$TUNNEL_URL")

ZONHAND_TUNNEL_URL="$TUNNEL_URL" node "$WEB_SERVER" "${SERVER_ARGS[@]}" &
SERVER_PID=$!

for _ in $(seq 1 40); do
    if curl -fsS "http://127.0.0.1:${PORT}/api/health" >/dev/null 2>&1; then
        break
    fi
    sleep 0.25
done

LAN_IP="$(ipconfig getifaddr en0 2>/dev/null || ipconfig getifaddr en1 2>/dev/null || true)"
echo "===================================================================="
echo "  zOnhand OS Web Live Simulator Ready (zOnhand v0.0.10)"
echo "  Local URL  : http://127.0.0.1:${PORT}"
if [ -n "$LAN_IP" ]; then
    echo "  LAN (Wi-Fi): http://${LAN_IP}:${PORT}"
fi
if [ -n "$TUNNEL_URL" ]; then
    echo "  HTTPS (4G) : ${TUNNEL_URL}"
fi
echo "===================================================================="

if command -v qrencode >/dev/null 2>&1; then
    QR_TARGET="${TUNNEL_URL:-${LAN_IP:+http://${LAN_IP}:${PORT}}}"
    if [ -n "${QR_TARGET:-}" ]; then
        echo "Scan QR on Android Chrome:"
        qrencode -t UTF8i "$QR_TARGET" || true
    fi
fi

wait "$SERVER_PID"
