@echo off
setlocal
chcp 65001 >nul
if not exist "%~dp0web\flasher\CAI_ZONHAND_WINDOWS.bat" (
  echo [LOI] Khong tim thay web\flasher\CAI_ZONHAND_WINDOWS.bat
  pause
  exit /b 1
)
call "%~dp0web\flasher\CAI_ZONHAND_WINDOWS.bat" %*
exit /b %ERRORLEVEL%
