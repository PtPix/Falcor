@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0run.ps1" %*
if not "%~1"=="" exit /b %errorlevel%
if errorlevel 1 (
    pause
    exit /b 1
)
