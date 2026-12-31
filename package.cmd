@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if not exist dist mkdir dist
if "%~1"=="" (copy /Y Lanpad\Lanpad.exe build\shipping.exe >nul) else (copy /Y "%~1" build\shipping.exe >nul)
if errorlevel 1 exit /b 1
pwsh -NoProfile -File tools\package.ps1 -Executable build\shipping.exe || exit /b 1
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
rc /nologo /fo build\setup.res src\setup.rc || exit /b 1
cl /nologo /utf-8 /std:c++20 /EHsc /W4 /O2 /MT /DUNICODE /D_UNICODE /Fobuild\setup.obj /Fe:dist\Lanpad-Setup-4.4.3.exe src\setup.cpp build\setup.res /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib ole32.lib uuid.lib
