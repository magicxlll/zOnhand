@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0"
title zOnhand OS - 1-Click USB Flasher (Metalio 4.7 Plus)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0_win_server.ps1"
if errorlevel 1 (
  echo.
  echo [LOI] Khong khoi dong duoc may chu Flasher cuc bo.
  echo Kiem tra Windows PowerShell va thu lai.
  pause
  exit /b 1
)
exit /b 0
