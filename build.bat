@echo off
cd /d "%~dp0"
where g++ >nul 2>nul || (echo g++ not found. Open a new window or install WinLibs. & pause & exit /b 1)
g++ -std=c++17 -O2 -Wall -Wextra -static -o zeroday.exe server/main.cpp server/http.cpp server/db.cpp server/crypto.cpp -lws2_32 -lbcrypt -lshell32
if errorlevel 1 (echo BUILD FAILED & pause & exit /b 1)
echo BUILD OK
