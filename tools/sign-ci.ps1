<# CI code signing for HyperIslandApp.exe. Never fails the build by itself (the workflow step is continue-on-error).
   - If the repository secret SIGNING_PFX_BASE64 (+ SIGNING_PFX_PASSWORD) exists, that certificate is used.
   - Otherwise a self-signed code-signing certificate is created for this run, the exe is signed + timestamped,
     and the public certificate is written next to it (HyperIslandApp.cer) so it can be trusted locally.
   A self-signed signature proves integrity (file not modified after the build), not a trusted publisher. #>
param([Parameter(Mandatory)][string]$File, [string]$Subject = 'CN=HyperIslandApp')
$ErrorActionPreference = 'Stop'
$tool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
  Where-Object { $_.FullName -match '\\x64\\' } | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $tool) { throw 'signtool.exe not found on this runner' }
$tsa = 'http://timestamp.digicert.com'
$pfx = $null
$args0 = @('sign', '/fd', 'SHA256', '/d', 'HyperIslandApp')
if ($env:SIGNING_PFX_BASE64) {
  $pfx = Join-Path $env:RUNNER_TEMP 'sign.pfx'
  [IO.File]::WriteAllBytes($pfx, [Convert]::FromBase64String($env:SIGNING_PFX_BASE64))
  $args0 += @('/f', $pfx)
  if ($env:SIGNING_PFX_PASSWORD) { $args0 += @('/p', $env:SIGNING_PFX_PASSWORD) }
  Write-Host 'Signing with the certificate from the SIGNING_PFX_BASE64 secret'
} else {
  $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $Subject -KeyAlgorithm RSA -KeyLength 3072 `
    -HashAlgorithm SHA256 -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(3)
  Export-Certificate -Cert $cert -FilePath (Join-Path (Split-Path $File) 'HyperIslandApp.cer') | Out-Null
  $args0 += @('/sha1', $cert.Thumbprint, '/s', 'My')
  Write-Host "Signing with a new self-signed certificate $($cert.Thumbprint)"
}
try {
  & $tool.FullName @args0 /tr $tsa /td SHA256 $File
  if ($LASTEXITCODE) { throw "timestamped signing failed ($LASTEXITCODE)" }
} catch {
  Write-Warning "$($_.Exception.Message) - retrying without a timestamp"
  & $tool.FullName @args0 $File
  if ($LASTEXITCODE) { throw "signtool failed ($LASTEXITCODE)" }
}
if ($pfx) { Remove-Item $pfx -Force -ErrorAction SilentlyContinue }
$sig = Get-AuthenticodeSignature $File
Write-Host "Signature: $($sig.Status) / signer: $($sig.SignerCertificate.Subject)"
if (-not $sig.SignerCertificate) { throw 'exe has no signature after signing' }
