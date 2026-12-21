@echo off
cd /d "%~dp0"
if not exist zeroday.exe call "%~dp0build.bat"
"%~dp0zeroday.exe" %*
if errorlevel 1 pause
