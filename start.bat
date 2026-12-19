@echo off
rem ParkFlow'u baslatir ve tarayicida acar. Gerekirse once derler.
cd /d "%~dp0"
if not exist build\parkflow.exe call "%~dp0build.bat" || exit /b 1
build\parkflow.exe serve --open %*
