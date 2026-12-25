@echo off
chcp 65001 >nul
if not exist "%~dp0keynest-time.ps1" (
  echo 請先把下載的壓縮檔解壓縮，再點兩下這個檔案。
  pause
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0keynest-time.ps1" -Install
pause
