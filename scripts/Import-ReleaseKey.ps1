#requires -Version 7.4
using namespace System.Security.Cryptography
param([string]$Backup, [string]$Unlock)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\Publisher.ps1"

function Select-LanpadBackup([string]$Title, [string]$Pattern) {
    Add-Type -AssemblyName System.Windows.Forms
    $dialog = [Windows.Forms.OpenFileDialog]::new()
    try {
        $dialog.Title = $Title
        $dialog.Filter = "Lanpad ($Pattern)|$Pattern"
        if ($dialog.ShowDialog() -ne 'OK') { throw 'Import cancelled.' }
        $dialog.FileName
    } finally { $dialog.Dispose() }
}

if (!$Backup) { $Backup = Select-LanpadBackup '选择加密的发布密钥备份' '*.p8' }
if (!$Unlock) { $Unlock = Select-LanpadBackup '选择单独保存的解锁文件' '*.key' }
$first = Get-Item -LiteralPath $Backup
$second = Get-Item -LiteralPath $Unlock
if ($second.Length -ne 32 -or $first.Length -lt 100 -or $first.Length -gt 4000) { throw 'Invalid backup files.' }
$password = [IO.File]::ReadAllBytes($second.FullName)
try {
    [byte[]]$data = $password + [IO.File]::ReadAllBytes($first.FullName)
    $signer = Open-LanpadBackup $data
    $signer.Dispose()
    $path = Get-LanpadKeyPath
    if ([IO.File]::Exists($path)) {
        # Check the existing key as well. Never replace a different or unreadable key.
        (Open-LanpadSigner).Dispose()
        Write-Host '本机已有匹配的发布密钥，备份验证通过。'
        return
    }
    $sealed = [ProtectedData]::Protect($data, $null, [DataProtectionScope]::CurrentUser)
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path)) | Out-Null
    $file = [IO.File]::Open($path, 'CreateNew', 'Write', 'None')
    try { $file.Write($sealed, 0, $sealed.Length) } finally { $file.Dispose() }
    (Open-LanpadSigner).Dispose()
    Write-Host '已验证公钥并为当前 Windows 用户导入发布密钥。'
} finally {
    [Array]::Clear($password)
    if ($data) { [Array]::Clear($data) }
}
