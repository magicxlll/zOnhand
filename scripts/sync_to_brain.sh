#!/usr/bin/env bash
set -euo pipefail

# Safely harvest zOnhand lessons & reference cases into $HOME/.zapp-brain
# without touching Git hooks or existing simulator/firmware build pipelines.
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"

if [ "${ZAPP_BRAIN_SKIP_SYNC:-0}" = "1" ]; then
  exit 0
fi

BRAIN_BIN=""
if command -v zapp-brain >/dev/null 2>&1; then
  BRAIN_BIN="$(command -v zapp-brain)"
elif [ -x "$HOME/.zapp-brain/bin/zapp-brain" ]; then
  BRAIN_BIN="$HOME/.zapp-brain/bin/zapp-brain"
fi

if [ -z "$BRAIN_BIN" ]; then
  echo "[zapp-brain] CLI not found; skipping zOnhand brain harvest."
  exit 0
fi

LESSONS_REL="docs/LESSONS_LEARNED.md"
if [ ! -f "$ROOT_DIR/$LESSONS_REL" ]; then
  echo "[zapp-brain] $LESSONS_REL not found; nothing to harvest."
  exit 0
fi

ARGS=(
  "harvest"
  "--app" "zonhand"
  "--from-dir" "$ROOT_DIR"
  "--lessons-file" "$LESSONS_REL"
  "--preserve-profile"
  "--push"
)

if [ "${ZAPP_BRAIN_NO_PUSH:-0}" = "1" ]; then
  ARGS+=("--no-push" "--no-pull")
fi

exec "$BRAIN_BIN" "${ARGS[@]}"
