#requires -Version 7.4
# Shared by the importer and the packager. Never create a new key on a missing-key error.
using namespace System.Security.Cryptography

function Get-LanpadKeyPath {
    Join-Path $env:LOCALAPPDATA 'Lanpad-Publisher\release-v2.dpapi'
}

function Open-LanpadBackup([byte[]]$Container) {
    if ($Container.Length -lt 100 -or $Container.Length -gt 4096) { throw 'Invalid key container.' }
    $password = [byte[]]::new(32)
    $encrypted = [byte[]]::new($Container.Length - 32)
    [Array]::Copy($Container, $password, 32)
    [Array]::Copy($Container, 32, $encrypted, 0, $encrypted.Length)
    $signer = [ECDsaCng]::new()
    try {
        $count = 0
        $signer.ImportEncryptedPkcs8PrivateKey($password, $encrypted, [ref]$count)
        $expected = [IO.File]::ReadAllBytes((Join-Path $PSScriptRoot '..\src\release.pub'))
        $actual = $signer.Key.Export([CngKeyBlobFormat]::EccPublicBlob)
        if ($count -ne $encrypted.Length -or
            [Convert]::ToHexString($actual) -cne [Convert]::ToHexString($expected)) {
            throw 'Release public key mismatch.'
        }
        return $signer
    } catch {
        $signer.Dispose()
        throw 'Invalid backup, unlock file or release public key. Nothing was imported.'
    } finally {
        [Array]::Clear($password)
    }
}

function Open-LanpadSigner {
    $path = Get-LanpadKeyPath
    if (![IO.File]::Exists($path)) { throw 'Missing publisher key. Run scripts\Import-ReleaseKey.ps1 first.' }
    $data = [ProtectedData]::Unprotect([IO.File]::ReadAllBytes($path), $null, [DataProtectionScope]::CurrentUser)
    try { Open-LanpadBackup $data } finally { [Array]::Clear($data) }
}
