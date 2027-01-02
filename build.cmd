@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
if not exist Lanpad mkdir Lanpad
fxc /nologo /O3 /T vs_4_0 /E vs /Vn lensVS /Fh build\lens_vs.h src\liquid.hlsl || exit /b 1
fxc /nologo /O3 /T ps_4_0 /E ps /Vn lensPS /Fh build\lens_ps.h src\liquid.hlsl || exit /b 1
fxc /nologo /O3 /D SOFT=1 /T ps_4_0 /E ps /Vn cpuPS /Fh build\cpu_ps.h src\liquid.hlsl || exit /b 1
fxc /nologo /O3 /T ps_4_0 /E islandPS /Vn islandPS92 /Fh build\island_ps.h src\island92.hlsl || exit /b 1
rc /nologo /fo build\lan.res src\lan.rc || exit /b 1
cl /nologo /utf-8 /std:c++20 /bigobj /EHsc /W4 /wd4244 /wd4267 /wd4305 /O1 /Gw /Zc:inline /MT /DUNICODE /D_UNICODE /Fobuild\ /Fe:Lanpad\Lanpad.exe src\main.cpp src\package_remove.cpp src\media.cpp build\lan.res /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib gdi32.lib d2d1.lib dxguid.lib dwrite.lib windowscodecs.lib ole32.lib uuid.lib d3d11.lib dcomp.lib dxgi.lib imm32.lib shlwapi.lib dwmapi.lib
if errorlevel 1 exit /b 1
if /i not "%~1"=="--verify-island" exit /b 0
cl /nologo /utf-8 /std:c++20 /bigobj /EHsc /W4 /wd4244 /wd4267 /wd4305 /O1 /Gw /Zc:inline /MT /DUNICODE /D_UNICODE /Fobuild\ /Fe:build\test92.exe src\verify92.cpp build\media.obj /link /SUBSYSTEM:CONSOLE user32.lib shell32.lib gdi32.lib d2d1.lib dxguid.lib dwrite.lib windowscodecs.lib ole32.lib uuid.lib d3d11.lib dcomp.lib dxgi.lib imm32.lib shlwapi.lib dwmapi.lib || exit /b 1
build\test92.exe
if errorlevel 1 exit /b 1
Lanpad\Lanpad.exe --verify-island-ui
exit /b %errorlevel%


