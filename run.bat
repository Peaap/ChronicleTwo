@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\pc-build\launch_ct_pre_ray_tracing.ps1" %*
exit /b %errorlevel%
