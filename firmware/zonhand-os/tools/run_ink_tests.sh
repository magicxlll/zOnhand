#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
FW_MAIN="$ROOT/firmware/zonhand-os/main"
BUILD_DIR="$ROOT/sim/zonhand-sim/build"
QA_UNIT_DIR="$BUILD_DIR/qa_ink_unit"
BIN="$BUILD_DIR/ink_host_test"

mkdir -p "$BUILD_DIR" "$QA_UNIT_DIR"

echo "==> [1/3] Compiling C host unit/property/visual test suite..."
clang -std=gnu11 -O2 -Wall -Wextra -Werror \
    -Wno-unused-parameter -Wno-unused-function -Wno-format \
    -DZONHAND_INK_HOST_TEST=1 \
    -I"$FW_MAIN" \
    -I"$FW_MAIN/font" \
    -I"$FW_MAIN/ink" \
    -I"$ROOT/sim/zonhand-sim/include" \
    "$ROOT/firmware/zonhand-os/tests/ink_host_test.c" \
    "$FW_MAIN/ink/platform/z_display_port.c" \
    "$FW_MAIN/ink/platform/z_refresh_sched.c" \
    "$FW_MAIN/ink/renderer/z_renderer.c" \
    "$FW_MAIN/ink/renderer/z_font_service.c" \
    "$FW_MAIN/ink/renderer/z_primitives.c" \
    "$FW_MAIN/ink/core/z_content_pack.c" \
    "$FW_MAIN/ink/core/z_store.c" \
    "$FW_MAIN/ink/core/z_reading_engine.c" \
    "$FW_MAIN/ink/core/z_reward_engine.c" \
    "$FW_MAIN/ink/core/z_achievement.c" \
    "$FW_MAIN/ink/core/z_luck_engine.c" \
    "$FW_MAIN/ink/core/z_home_engine.c" \
    "$FW_MAIN/ink/ink_space/z_ink_space_model.c" \
    "$FW_MAIN/ink/ink_space/z_ink_space_api.c" \
    "$FW_MAIN/ink/ui/z_ink_home_views.c" \
    "$ROOT/sim/zonhand-sim/src/cJSON.c" \
    -I/opt/homebrew/include \
    -lz -lm -lcurl \
    -o "$BIN"

echo "==> [2/3] Booting local Ink Space server on 18788..."
PORT=18788 INK_SPACE_MEMORY=1 INK_SPACE_DISABLE_COOLDOWN=1 \
    node "$ROOT/server/ink-space-worker/local_server.mjs" >"$BUILD_DIR/ink_host_server.log" 2>&1 &
SRV_PID=$!
trap 'kill "$SRV_PID" 2>/dev/null || true' EXIT

for _ in $(seq 1 30); do
    if curl -fsS "http://127.0.0.1:18788/health" >/dev/null 2>&1; then
        break
    fi
    sleep 0.1
done
curl -fsS "http://127.0.0.1:18788/health" >/dev/null

echo "==> [3/3] Running ink_host_test..."
(
    cd "$ROOT"
    Z_QA_UNIT_DIR="$QA_UNIT_DIR" \
    INK_SPACE_TEST_URL="http://127.0.0.1:18788" \
    "$BIN"
)
