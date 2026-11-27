@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0amalgamate.ps1" %*
exit /b %ERRORLEVEL%
