#!/usr/bin/env bash
cd "$(dirname "$0")" || exit 1
bash scripts/flash_usb.sh "$@"
echo ""
read -r -p "Nhấn [Enter] để đóng cửa sổ..." _
