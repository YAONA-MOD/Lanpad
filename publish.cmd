@echo off
setlocal
cd /d "%~dp0"
set "target=%~1"
if not defined target set "target=%LANPAD_SSH%"
if not defined target set /p "target=SSH target (user@server or SSH config alias): "
call build.cmd || exit /b 1
call package.cmd || exit /b 1
python tools\publish.py "%target%" || exit /b 1
Lanpad\Lanpad.exe --probe-update
exit /b %errorlevel%
