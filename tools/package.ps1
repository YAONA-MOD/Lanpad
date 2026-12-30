param([string]$Executable)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$name="Lanpad.Release.$([IO.Path]::GetFileName($root))"
$provider=[Security.Cryptography.CngProvider]::MicrosoftSoftwareKeyStorageProvider
$public=Join-Path $root 'src\release.pub'
if([Security.Cryptography.CngKey]::Exists($name,$provider)){
    $key=[Security.Cryptography.CngKey]::Open($name,$provider)
}else{
    if(Test-Path -LiteralPath $public){throw 'Original release key unavailable. Do not silently replace the verification key.'}
    $options=[Security.Cryptography.CngKeyCreationParameters]::new()
    $options.Provider=$provider
    $options.KeyUsage=[Security.Cryptography.CngKeyUsages]::Signing
    $key=[Security.Cryptography.CngKey]::Create([Security.Cryptography.CngAlgorithm]::ECDsaP256,$name,$options)
}
$blob=$key.Export([Security.Cryptography.CngKeyBlobFormat]::EccPublicBlob)
if(Test-Path -LiteralPath $public){
    if([Convert]::ToBase64String([IO.File]::ReadAllBytes($public)) -ne [Convert]::ToBase64String($blob)){throw 'Unexpected release key'}
}else{[IO.File]::WriteAllBytes($public,$blob)}
if($Executable){
    $file=Get-Item -LiteralPath $Executable
    $v=$file.VersionInfo
    [uint32]$version=$v.FileMajorPart*10000+$v.FileMinorPart*100+$v.FileBuildPart
    $ms=[IO.MemoryStream]::new()
    $writer=[IO.BinaryWriter]::new($ms)
    $writer.Write([Text.Encoding]::ASCII.GetBytes("LANPAD01"))
    $writer.Write($version)
    $writer.Write([IO.File]::ReadAllBytes($file.FullName))
    $ecdsa=[Security.Cryptography.ECDsaCng]::new($key)
    $sig=$ecdsa.SignData($ms.ToArray(),[Security.Cryptography.HashAlgorithmName]::SHA256)
    $writer.Write($sig)
    [IO.Directory]::CreateDirectory((Join-Path $root "dist"))|Out-Null
    [IO.File]::WriteAllBytes((Join-Path $root "dist\Lanpad.lpu"),$ms.ToArray())
    # The online feed has its own signed header. Notes are UTF-8, one line per bullet.
    $package=$ms.ToArray()
    $hash=[Convert]::ToHexString([Security.Cryptography.SHA256]::HashData($package)).ToLowerInvariant()
    $notes=@(Get-Content -LiteralPath (Join-Path $root "tools\release-notes.txt") -Encoding utf8 | Where-Object { $_.Trim() })
    if($notes.Count -lt 1 -or $notes.Count -gt 3 -or ($notes | Where-Object {$_.Length -gt 29 -or $_.Contains([char]9)})){throw 'Expected 1-3 short release notes'}
    $feed=@('LANFEED1',"$version","$($package.Length)",$hash)+$notes
    $body=[Text.Encoding]::UTF8.GetBytes(($feed -join [char]10))
    $signature=$ecdsa.SignData($body,[Security.Cryptography.HashAlgorithmName]::SHA256)
    [IO.File]::WriteAllBytes((Join-Path $root "dist\stable.bin"),[byte[]]($body+$signature))
    $writer.Dispose()
    $ecdsa.Dispose()
}
$key.Dispose()
