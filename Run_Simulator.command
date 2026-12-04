#!/bin/bash
# ==============================================================================
# zOnhand - Metalio E-Ink 4.7 Plus 1-Click Launcher (macOS)
# Double-click this file in macOS Finder to start!
# ==============================================================================

DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR"

clear
echo "================================================================================"
echo "      zOnhand — Metalio E-Ink 4.7 Plus Realistic Simulator (macOS)"
echo "        Kích thước chuẩn: 71mm x 122mm | Màn hình 4.7 inch E-Ink ED047TC1"
echo "        Vỏ máy Unibody CNC | Frontlight 2 kênh | Khóa tỷ lệ 71:122 | Kéo thả sách"
echo "================================================================================"
echo ""
echo "  [1] 🚀 Khởi Chạy Giao Diện Studio 1-Click (zOnhand.app) [MẶC ĐỊNH - ĐẦY ĐỦ FW]"
echo "  [2] 📖 Chạy Máy Ảo dpReader 31 v1.2.1-vn (Sách E-Ink, Phông Việt, Đèn nền)"
echo "  [3] ⚡️ Chạy Firmware Gốc CloudZao Metalio Plus (Khung Unibody 71:122)"
echo "  [4] 📦 Chạy Ricky OS v1.2.9 (CrossPoint 16MB Image)"
echo "  [5] 🔗 Chạy Crosslink E-Reader (16MB Image)"
echo "  [6] 🎨 Chạy Crosspink Pixel UI (16MB Image)"
echo "  [7] 📂 Mở Thư Mục Thẻ Nhớ Ảo SD (Cài sách EPUB/TXT, phông chữ, firmware .bin)"
echo "  [8] ⚡️ Chạy Kiểm Thử Tự Động Toàn Diện (--test mode)"
echo "  [9] 🔄 Biên Dịch / Làm Mới Toàn Bộ Máy Ảo"
echo "  [0] Thoát"
echo ""
read -p "Chọn tác vụ [1]: " choice
choice=${choice:-1}

case "$choice" in
    1)
        echo "==> Đang khởi chạy zOnhand.app..."
        open "$DIR/zOnhand.app"
        ;;
    2)
        echo "==> Đang khởi chạy máy ảo dpReader 31 v1.2.1-vn..."
        cd "$DIR/sim/dpReader-sim"
        if [ ! -f "dpReader_sim" ]; then
            echo "==> Đang tự động biên dịch máy ảo lần đầu..."
            make -j4
        fi
        ./dpReader_sim
        ;;
    3)
        echo "==> Đang khởi chạy Firmware gốc CloudZao Metalio Plus (Khung vỏ Unibody)..."
        "$DIR/sim/ebook-emulator/build-ebook/bin/ebook_sim"
        ;;
    4)
        echo "==> Đang khởi chạy Ricky OS v1.2.9..."
        cd "$DIR/sim/dpReader-sim"
        ./dpReader_sim
        ;;
    5)
        echo "==> Đang khởi chạy Crosslink E-Reader..."
        cd "$DIR/sim/dpReader-sim"
        ./dpReader_sim
        ;;
    6)
        echo "==> Đang khởi chạy Crosspink Pixel UI..."
        cd "$DIR/sim/dpReader-sim"
        ./dpReader_sim
        ;;
    7)
        echo "==> Đang mở thư mục thẻ nhớ ảo SD trong Finder..."
        mkdir -p "$DIR/storage/sdcard/books"
        mkdir -p "$DIR/storage/sdcard/fonts"
        mkdir -p "$DIR/storage/firmware"
        open "$DIR/storage"
        ;;
    8)
        echo "==> Đang chạy kiểm thử tự động toàn diện..."
        "$DIR/sim/run.sh" --test
        ;;
    9)
        echo "==> Đang biên dịch lại toàn bộ máy ảo..."
        make -C "$DIR/sim/dpReader-sim" -j4
        make -C "$DIR/sim/ebook-emulator/build-ebook" ebook_sim -j4
        swiftc -O -target arm64-apple-macos12.0 -o "$DIR/launcher/macOS/zOnhand" "$DIR/launcher/macOS/main.swift"
        cp "$DIR/launcher/macOS/zOnhand" "$DIR/zOnhand.app/Contents/MacOS/zOnhand"
        echo "==> Hoàn tất biên dịch!"
        ;;
    0)
        echo "Tạm biệt!"
        exit 0
        ;;
    *)
        echo "Lựa chọn không hợp lệ."
        ;;
esac
