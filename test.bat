@echo off
rem Tum otomatik testleri calistirir.
cd /d "%~dp0"
if not exist build\tests.exe call "%~dp0build.bat" || exit /b 1
build\tests.exe %*
