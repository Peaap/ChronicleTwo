@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\pc-build\build_windows_native.ps1" %*
if errorlevel 1 exit /b %errorlevel%
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\windows\start-launcher.ps1" -BuildOnly
exit /b %errorlevel%
