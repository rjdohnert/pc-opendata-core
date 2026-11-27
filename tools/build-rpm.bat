@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-rpm.ps1" %*
exit /b %ERRORLEVEL%
