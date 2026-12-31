@echo off
setlocal
cd /d "%~dp0.."
where pwsh.exe >nul 2>nul || (echo Install PowerShell 7.4 or later first. & pause & exit /b 1)
pwsh.exe -NoProfile -STA -File "%~dp0Import-ReleaseKey.ps1"
set result=%errorlevel%
pause
exit /b %result%
