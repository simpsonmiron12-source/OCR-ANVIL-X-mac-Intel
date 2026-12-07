@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul
if not errorlevel 1 (
  py -3 mac_cloud_builder.py
) else (
  where python >nul 2>nul
  if errorlevel 1 (
    echo ERROR: Python 3 is required for the macOS Cloud GUI.
    pause
    exit /b 1
  )
  python mac_cloud_builder.py
)
if errorlevel 1 pause
