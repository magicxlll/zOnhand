#!/usr/bin/env bash
# Double-click macOS Finder launcher for zOnhand OS Web Flasher.
set -euo pipefail

DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"

exec "$DIR/scripts/launch_flasher.sh" "$@"
