@echo off
taskkill /im zeroday.exe /f >nul 2>nul && echo ZeroDay stopped || echo ZeroDay is not running
timeout /t 2 >nul
