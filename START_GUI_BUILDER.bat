@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul
if %errorlevel% equ 0 (
  py -3 gui_builder.py
) else (
  where python >nul 2>nul
  if %errorlevel% equ 0 (
    python gui_builder.py
  ) else (
    echo Python 3 is required to run the Windows GUI builder.
    pause
    exit /b 1
  )
)
if errorlevel 1 pause
