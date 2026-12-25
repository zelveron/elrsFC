@echo off
setlocal
cd /d "%~dp0"
if exist "%LocalAppData%\Programs\Python\Python312\python.exe" (
    "%LocalAppData%\Programs\Python\Python312\python.exe" -B mini.py update
) else (
    py -3 -B mini.py update
)
if errorlevel 1 echo Update did not complete. Read the messages above before retrying.
pause
