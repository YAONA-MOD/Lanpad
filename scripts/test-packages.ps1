# Verify staged installers without touching the installed launcher or starting any driver.
param([switch]$Offline, [switch]$Download)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$shipping = Join-Path $root 'build\shipping.exe'
$source = Join-Path $root 'build\air-integration\out\LanpadAir-source.zip'
$version = (Get-Item -LiteralPath $shipping).VersionInfo.FileVersion
$stage = Join-Path $root ('build\check-packages-' + [guid]::NewGuid().ToString('N'))

function Invoke-LauncherCheck([string]$File, [string]$Argument, [int]$Expected = 0) {
    $p = Start-Process -FilePath $File -ArgumentList $Argument -WindowStyle Hidden -PassThru -Wait
    if ($p.ExitCode -ne $Expected) { throw "$File $Argument returned $($p.ExitCode), expected $Expected" }
}
function Assert-SamePackageFile([string]$Left, [string]$Right) {
    if ((Get-FileHash -LiteralPath $Left).Hash -ne (Get-FileHash -LiteralPath $Right).Hash) {
        throw "File mismatch: $Left"
    }
}

$variants = @('Setup', 'Light')
if ($Offline) { $variants += 'Offline' }
foreach ($variant in $variants) {
    $folder = New-Item -Path (Join-Path $stage $variant) -ItemType Directory -Force
    $name = "Lanpad-$variant-$version.exe"
    $installer = Join-Path $folder.FullName $name
    Copy-Item -LiteralPath (Join-Path $root "dist\$name") -Destination $installer
    Invoke-LauncherCheck $installer '--test-install'
    $app = Join-Path $folder.FullName 'install-check\Lanpad'
    $program = Join-Path $app 'Lanpad.exe'
    Assert-SamePackageFile $program $shipping
    Assert-SamePackageFile (Join-Path $app 'LanpadAir-source.zip') $source
    $driver = Join-Path $app 'Updates\USBip-0.9.8.1-x64.bin'
    if ((Test-Path -LiteralPath $driver) -ne ($variant -eq 'Offline')) { throw "Wrong cache in $name" }
    Invoke-LauncherCheck $program '--verify-air'
    if ($variant -eq 'Offline') {
        [IO.File]::WriteAllBytes($driver, [byte[]]@(1,2,3))
        Invoke-LauncherCheck $program '--verify-air' 1
    } elseif ($variant -eq 'Light' -and $Download) {
        Invoke-LauncherCheck $program '--verify-air-download'
    }
    Write-Output "PASS $name ($((Get-Item -LiteralPath $installer).Length) bytes)"
}
Write-Output "Checked installations in $stage"
