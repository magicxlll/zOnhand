#!/bin/bash
set -e

DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$DIR/.." && pwd)"

echo "==> Building native macOS 1-Click App Launcher..."
swiftc -O "$DIR/macOS/main.swift" -o "$DIR/macOS/zOnhandLauncher"

APP_PATH="$ROOT/zOnhand.app"
echo "==> Packaging into $APP_PATH..."
rm -rf "$APP_PATH"
mkdir -p "$APP_PATH/Contents/MacOS"
mkdir -p "$APP_PATH/Contents/Resources"

cp "$DIR/macOS/zOnhandLauncher" "$APP_PATH/Contents/MacOS/zOnhand"
chmod +x "$APP_PATH/Contents/MacOS/zOnhand"

cat << 'EOF' > "$APP_PATH/Contents/Info.plist"
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>zOnhand</string>
    <key>CFBundleIdentifier</key>
    <string>com.metalio.zonhand</string>
    <key>CFBundleName</key>
    <string>zOnhand</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>1.2.0</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>LSMinimumSystemVersion</key>
    <string>12.0</string>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
EOF

echo "==> Done! zOnhand.app is ready at root of project."
