@echo off
python.exe "%~dp0tools\pc-build\validate.py" %*
exit /b %errorlevel%
