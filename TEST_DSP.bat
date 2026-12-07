@echo off
setlocal
cd /d "%~dp0"
cmake -S . -B build\DSP -DRUPTURE_DSP_ONLY=ON
if errorlevel 1 exit /b 1
cmake --build build\DSP --config Release
if errorlevel 1 exit /b 1
ctest --test-dir build\DSP -C Release --output-on-failure
if errorlevel 1 exit /b 1
pause
