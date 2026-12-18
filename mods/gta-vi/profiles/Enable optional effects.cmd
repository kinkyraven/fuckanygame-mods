@echo off
setlocal
tasklist /FI "IMAGENAME eq fag-desktop.exe" | findstr /I /L "fag-desktop.exe" >nul
if not errorlevel 1 (
    echo Close FAG first
) else (
    python -B "%~dp0profiles.py" --bind "%APPDATA%\com.fuckanygame.desktop"
)
pause
