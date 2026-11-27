@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-wasm.ps1" %*
exit /b %ERRORLEVEL%
