#requires -Version 7.4
using namespace System.Security.Cryptography
param([string]$Executable, [switch]$Bridge)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
. "$root\scripts\Publisher.ps1"

function Get-BridgeSigner {
    # Only the original Windows account can issue the one-time 4.4.3 bridge.
    $key = [CngKey]::Open('Lanpad.Release.Lan', [CngProvider]::MicrosoftSoftwareKeyStorageProvider)
    try {
        $expected = [IO.File]::ReadAllBytes((Join-Path $root 'src\legacy.pub'))
        $blob = $key.Export([CngKeyBlobFormat]::EccPublicBlob)
        if ([Convert]::ToHexString($blob) -cne [Convert]::ToHexString($expected)) {
            throw 'Unexpected legacy key.'
        }
        return [ECDsaCng]::new($key)
    } finally { $key.Dispose() }
}

$dest=Join-Path $root 'dist'
if($Bridge){
    $dest=Join-Path $dest 'legacy'
    $ecdsa=Get-BridgeSigner
}else{
    $ecdsa=Open-LanpadSigner
}
try {
    if(!$Executable){ Write-Host 'Publisher key matches the pinned public key.'; return }
    $file=Get-Item -LiteralPath $Executable
    $v=$file.VersionInfo
    [uint32]$version=$v.FileMajorPart*10000+$v.FileMinorPart*100+$v.FileBuildPart
    if($version -lt 40403 -or ($Bridge -and $version -ne 40403)){throw 'Unexpected release version.'}
    $notes=@(Get-Content -LiteralPath (Join-Path $root 'tools\release-notes.txt') -Encoding utf8 | Where-Object { $_.Trim() })
    if($notes.Count -lt 1 -or $notes.Count -gt 3 -or ($notes | Where-Object {$_.Length -gt 29 -or $_.Contains([char]9)})){throw 'Expected 1-3 short release notes'}
    $ms=[IO.MemoryStream]::new()
    $writer=[IO.BinaryWriter]::new($ms)
    try {
        $writer.Write([Text.Encoding]::ASCII.GetBytes('LANPAD01'))
        $writer.Write($version)
        $writer.Write([IO.File]::ReadAllBytes($file.FullName))
        $writer.Write($ecdsa.SignData($ms.ToArray(),[HashAlgorithmName]::SHA256))
        $package=$ms.ToArray()
    } finally { $writer.Dispose(); $ms.Dispose() }
    $hash=[Convert]::ToHexString([SHA256]::HashData($package)).ToLowerInvariant()
    $feed=@('LANFEED1',"$version","$($package.Length)",$hash)+$notes
    $body=[Text.Encoding]::UTF8.GetBytes(($feed -join [char]10))
    $signature=$ecdsa.SignData($body,[HashAlgorithmName]::SHA256)
    [IO.Directory]::CreateDirectory($dest) | Out-Null
    [IO.File]::WriteAllBytes((Join-Path $dest 'Lanpad.lpu'),$package)
    [IO.File]::WriteAllBytes((Join-Path $dest 'stable.bin'),[byte[]]($body+$signature))
} finally { $ecdsa.Dispose() }
