@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\pc-build\build_windows_native.ps1" %*
exit /b %errorlevel%
