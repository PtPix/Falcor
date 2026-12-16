@echo off
call "%~dp0Start.cmd" -Compare -Preset Uniform %*
if errorlevel 1 pause
