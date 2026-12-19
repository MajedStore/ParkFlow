@echo off
rem ParkFlow derleme betigi: g++ (MinGW-w64 / GCC 9+) gerekir.
setlocal enabledelayedexpansion
cd /d "%~dp0"
where g++ >nul 2>nul
if errorlevel 1 (
  echo HATA: g++ bulunamadi. MinGW-w64 kurup PATH'e ekleyin ^(ornegin: scoop install gcc^).
  exit /b 1
)
if not exist build mkdir build
set "FLAGS=-std=c++17 -O2 -Wall -Wextra -static -Isrc"
set "LIBS=-lws2_32 -lshell32"
set "CORE="
for %%d in (architecture assembly optimization parking simulation benchmark server) do for %%f in (src\%%d\*.cpp) do set "CORE=!CORE! src\%%d\%%~nxf"
echo [1/2] parkflow.exe derleniyor...
g++ %FLAGS% src\main.cpp !CORE! -o build\parkflow.exe %LIBS% || exit /b 1
echo [2/2] tests.exe derleniyor...
g++ %FLAGS% tests\tests.cpp tests\test_cpu.cpp tests\test_final.cpp !CORE! -o build\tests.exe %LIBS% || exit /b 1
echo Derleme tamamlandi.
