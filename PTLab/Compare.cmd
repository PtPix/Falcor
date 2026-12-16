@echo off
setlocal
set "PTLAB_EXPERIMENT=Lighting"
call "%~dp0Start.cmd" %*
exit /b %errorlevel%
