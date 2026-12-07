@echo off
setlocal
cd /d "%~dp0"
if "%~1"=="" (
  echo Usage: BUILD_WINDOWS.bat ^[vst3^|standalone^|all^|installer^]
  echo Launch START_GUI_BUILDER.bat for automatic dependency detection.
  exit /b 1
)
where py >nul 2>nul
if %errorlevel% equ 0 (py -3 gui_builder.py --cli "%~1") else (python gui_builder.py --cli "%~1")
if errorlevel 1 pause
