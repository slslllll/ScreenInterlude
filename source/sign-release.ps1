param(
 [Parameter(Mandatory)][string]$KeyPath,
 [Parameter(Mandatory)][string]$ExePath,
 [Parameter(Mandatory)][string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
$key = [System.Security.Cryptography.ECDsa]::Create()
try {
 $secret = [System.Security.Cryptography.ProtectedData]::Unprotect(
  [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $KeyPath).Path), $null, 'CurrentUser')
 $read = 0
 $key.ImportECPrivateKey($secret, [ref]$read)
 if ($read -ne $secret.Length) { throw 'Invalid publisher key.' }
 $public = $key.ExportParameters($false).Q
 $expected = [regex]::Matches((Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'update-public-key.h')),
  '0x([0-9a-fA-F]{2})') | ForEach-Object { $_.Groups[1].Value }
 if ([Convert]::ToHexString([byte[]]($public.X + $public.Y)) -ne ($expected -join '')) {
  throw 'The publisher key does not match the public key built into the app.'
 }
 $binary = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $ExePath).Path)
 $format = [System.Security.Cryptography.DSASignatureFormat]::IeeeP1363FixedFieldConcatenation
 $hash = [System.Security.Cryptography.HashAlgorithmName]::SHA256
 $signature = $key.SignData($binary, $hash, $format)
 if ($signature.Length -ne 64 -or -not $key.VerifyData($binary, $signature, $hash, $format)) {
  throw 'Could not verify the update signature.'
 }
 $directory = (New-Item -ItemType Directory -Force -Path $OutputDirectory).FullName
 $asset = Join-Path $directory 'ScreenInterlude-Windows-x64'
 [IO.File]::WriteAllBytes($asset + '.exe', $binary)
 [IO.File]::WriteAllBytes($asset + '.sig', $signature)
 Write-Output ($asset + '.exe'), ($asset + '.sig')
} finally {
 if ($secret) { [Array]::Clear($secret) }
 $key.Dispose()
}
