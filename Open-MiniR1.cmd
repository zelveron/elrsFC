@echo off
setlocal
cd /d "%~dp0"
set "python=%USERPROFILE%\.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe"
if exist "%python%" (
 "%python%" -B console.py
) else (
 py -3 -B console.py
)
if errorlevel 1 pause
