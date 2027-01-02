@echo off
setlocal
cd /d "%~dp0"
if not exist build mkdir build
if not exist dist mkdir dist
if "%~1"=="" (copy /Y Lanpad\Lanpad.exe build\shipping.exe >nul) else (copy /Y "%~1" build\shipping.exe >nul)
if errorlevel 1 exit /b 1
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
set "AIR_FLAGS="
if /i "%~2"=="--offline" set "AIR_FLAGS=--offline"
python tools\build_air.py --embed %AIR_FLAGS% || exit /b 1
rem The website publisher verifies the whole uncompressed program inside Setup.
call :setup Setup "" || exit /b 1
call :setup Light "/d LANPAD_COMPACT" || exit /b 1
if defined AIR_FLAGS call :setup Offline "/d LANPAD_COMPACT /d LANPAD_OFFLINE" || exit /b 1
exit /b 0

:setup
rc /nologo %~2 /fo build\setup.res src\setup.rc || exit /b 1
cl /nologo /utf-8 /std:c++20 /EHsc /W4 /O1 /MT /DUNICODE /D_UNICODE /Fobuild\setup.obj /Fe:dist\Lanpad-%~1-10.4.0.exe src\setup.cpp build\setup.res /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib ole32.lib uuid.lib || exit /b 1
exit /b 0
