@echo off
if not "%~1"=="" goto direct
start "" "%~dp0..\DarkChronicle.Launcher.exe" "%~dp0."
exit /b %errorlevel%
:direct
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\pc-build\launch_windows_native.ps1" %*
exit /b %errorlevel%
