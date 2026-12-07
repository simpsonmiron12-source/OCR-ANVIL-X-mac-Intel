@echo off
setlocal
cd /d "%~dp0"
where py >nul 2>nul
if not errorlevel 1 (
  py -3 mac_cloud_builder.py --cli %*
) else (
  python mac_cloud_builder.py --cli %*
)
if errorlevel 1 pause
