#!/usr/bin/env bash
# Publish zOnhand release to GitHub Releases and verify live OTA feed + firmware asset.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

VERSION="$(python3 - <<'PY'
import json
from pathlib import Path
print(json.loads(Path("firmware/zonhand-os/boards/metalio47/board.json").read_text())["version"])
PY
)"
TAG="v${VERSION}"
REL_DIR="$ROOT/releases/${TAG}"
OTA_FEED="$ROOT/ota/metalio-s31-update.json"

echo "[publish] Verifying release zOnhand ${VERSION}..."
python3 firmware/zonhand-os/tools/verify_zonhand_release.py
bash scripts/pack_1click_installer.sh

python3 - "$VERSION" "$REL_DIR" "$OTA_FEED" <<'PY'
import hashlib
import json
import sys
from pathlib import Path

version, rel_dir, ota_feed = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3])
if not ota_feed.is_file():
    raise SystemExit(f"Missing OTA feed: {ota_feed}")
data = json.loads(ota_feed.read_text(encoding="utf-8"))
app_bin = rel_dir / "zOnhand_metalio47_firmware.bin"
if not app_bin.is_file():
    raise SystemExit(f"Missing firmware binary: {app_bin}")
sha = hashlib.sha256(app_bin.read_bytes()).hexdigest()
size = app_bin.stat().st_size
assert data["version"] == version, f"feed version {data['version']} != {version}"
assert data["sha256"] == sha, f"feed sha256 {data['sha256']} != {sha}"
assert data["size"] == size, f"feed size {data['size']} != {size}"
print(f"[publish] Verified OTA feed: version={version}, size={size}, sha256={sha}")
PY

ASSETS=(
    "$REL_DIR/zOnhand_metalio47_firmware.bin"
    "$REL_DIR/zOnhand_metalio47_full.bin"
    "$ROOT/releases/zOnhand-1Click-Installer.zip"
    "$REL_DIR/SHA256SUMS.txt"
    "$REL_DIR/manifest.json"
)

for f in "${ASSETS[@]}"; do
    if [ ! -f "$f" ]; then
        echo "[publish] ERROR: missing asset $f" >&2
        exit 1
    fi
done

NOTES_FILE="$(mktemp)"
trap 'rm -f "$NOTES_FILE"' EXIT
python3 - "$OTA_FEED" "$NOTES_FILE" "$TAG" <<'PY'
import json
import sys
from pathlib import Path

feed = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
Path(sys.argv[2]).write_text(
    f"# zOnhand {sys.argv[3]} (Metalio E-Ink 4.7 Plus)\n\n"
    f"{feed['notes']}\n\n"
    f"- **App SHA-256:** `{feed['sha256']}`\n"
    f"- **App Size:** `{feed['size']} bytes`\n"
    f"- **OTA Layout:** `{feed['layout']}` (`16 MB DIO @ 80 MHz`, Web Serial `115,200 baud`)\n",
    encoding="utf-8",
)
PY

if gh release view "$TAG" >/dev/null 2>&1; then
    echo "[publish] Updating existing release ${TAG}..."
    gh release edit "$TAG" --title "zOnhand ${TAG}" --notes-file "$NOTES_FILE"
    gh release upload "$TAG" "${ASSETS[@]}" --clobber
else
    echo "[publish] Creating GitHub release ${TAG}..."
    gh release create "$TAG" "${ASSETS[@]}" \
        --target main \
        --title "zOnhand ${TAG}" \
        --notes-file "$NOTES_FILE"
fi

echo "[publish] Verifying live HTTPS OTA feed & asset download..."
FEED_URL="https://raw.githubusercontent.com/magicxlll/zOnhand/main/ota/metalio-s31-update.json"
BIN_URL="https://github.com/magicxlll/zOnhand/releases/download/${TAG}/zOnhand_metalio47_firmware.bin"

FEED_JSON=""
for attempt in 1 2 3 4 5; do
    if FEED_JSON="$(curl -fsSL "${FEED_URL}?cb=$(date +%s)")" && [ -n "$FEED_JSON" ]; then
        break
    fi
    sleep 2
done
python3 - "$VERSION" "$FEED_JSON" <<'PY'
import json, sys
data = json.loads(sys.argv[2])
assert data["version"] == sys.argv[1], f"Live feed mismatch: {data}"
print(f"[publish] Live feed HTTP 200 OK: version={data['version']}, size={data['size']}")
PY

EXPECTED_SIZE="$(stat -f%z "$REL_DIR/zOnhand_metalio47_firmware.bin" 2>/dev/null || stat -c%s "$REL_DIR/zOnhand_metalio47_firmware.bin")"
HEADERS="$(curl -fsSLI "$BIN_URL" | tr -d '\r')"
echo "$HEADERS" | grep -qE "^HTTP/[0-9.]+ 200"
echo "$HEADERS" | grep -qiE "^content-length:[[:space:]]*${EXPECTED_SIZE}$"
echo "[publish] Verified live asset HTTP 200 & Content-Length=${EXPECTED_SIZE}: ${BIN_URL}"
