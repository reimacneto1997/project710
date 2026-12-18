@echo off
cd /d "%~dp0"
if not exist otserv-source.exe (
    echo Source-built Windows x64 server is missing.
    pause
    exit /b 1
)
otserv-source.exe
pause
