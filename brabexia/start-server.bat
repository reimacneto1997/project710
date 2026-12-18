@echo off
cd /d "%~dp0"
if not exist otserv.exe (
    echo Brabexia Windows server executable is missing.
    pause
    exit /b 1
)
otserv.exe
pause
