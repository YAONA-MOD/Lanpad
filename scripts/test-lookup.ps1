$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Visual Studio C++ x64 tools are required.' }
    $vc = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    New-Item -ItemType Directory -Path build -Force | Out-Null
    $line = 'call "' + $vc + '" >nul && rc /nologo /fo build\lookup.res src\lan.rc && cl /nologo /utf-8 /std:c++20 /O1 /Gw /Zc:inline /EHsc /W4 /wd4244 /wd4267 /wd4305 /MT /DUNICODE /D_UNICODE /Fobuild\verify_lookup.obj /Fe:build\verify_lookup.exe src\verify_lookup.cpp build\lookup.res /link user32.lib shell32.lib ole32.lib uuid.lib shlwapi.lib'
    & cmd.exe /d /c $line
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    & .\build\verify_lookup.exe
    if ($LASTEXITCODE) { throw 'Search mismatch' }
} finally { Pop-Location }
