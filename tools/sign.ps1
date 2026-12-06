<# Signs FluxIsland.exe (used locally and by the CI workflow).
   Certificate, first match wins:
     1. -PfxBase64 / $env:SIGNING_PFX_BASE64 (+ -PfxPassword / $env:SIGNING_PFX_PASSWORD): your own certificate.
     2. An existing self-signed code-signing cert with -Subject in CurrentUser\My (created once if missing;
        NON-EXPORTABLE private key, so there is no PFX and no password).
   For a self-signed cert the public certificate is written next to the exe (FluxIsland.cer) so it can be
   trusted locally. A self-signed signature proves integrity (file not modified after the build), not a
   trusted publisher. Timestamping needs the timestamp server (the signing machine goes online, never the
   app); if it is unreachable the file is signed without a timestamp. #>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$File,
      [string]$Subject = 'CN=FluxIsland (self-signed)',
      [string]$PfxBase64 = $env:SIGNING_PFX_BASE64,
      [string]$PfxPassword = $env:SIGNING_PFX_PASSWORD,
      [string]$TimestampUrl = 'http://timestamp.digicert.com',
      [switch]$TrustForCurrentUser)
$ErrorActionPreference = 'Stop'
$signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
  Where-Object { $_.FullName -match '\\x64\\' } | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $signtool) { throw 'signtool.exe not found (install the Windows SDK signing tools)' }

$args0 = @('sign', '/fd', 'SHA256', '/d', 'Flux Island')
$pfx = $null
if ($PfxBase64) {
  $pfx = Join-Path ([IO.Path]::GetTempPath()) ('flux-sign-' + [guid]::NewGuid() + '.pfx')
  [IO.File]::WriteAllBytes($pfx, [Convert]::FromBase64String($PfxBase64))
  $args0 += @('/f', $pfx)
  if ($PfxPassword) { $args0 += @('/p', $PfxPassword) }
  Write-Host 'Signing with the supplied PFX certificate'
} else {
  $cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
    Where-Object { $_.Subject -eq $Subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date).AddDays(7) } |
    Sort-Object NotAfter -Descending | Select-Object -First 1
  if (-not $cert) {
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $Subject -KeyAlgorithm RSA -KeyLength 3072 `
      -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -CertStoreLocation Cert:\CurrentUser\My `
      -NotAfter (Get-Date).AddYears(3)
    Write-Host "Created self-signed certificate $($cert.Thumbprint)"
  }
  $cer = Join-Path (Split-Path -Parent (Resolve-Path $File)) 'FluxIsland.cer'
  Export-Certificate -Cert $cert -FilePath $cer | Out-Null
  if ($TrustForCurrentUser) {   # makes 'signtool verify /pa' and file Properties show a valid chain (confirmation dialog)
    Import-Certificate -FilePath $cer -CertStoreLocation Cert:\CurrentUser\TrustedPublisher | Out-Null
    Import-Certificate -FilePath $cer -CertStoreLocation Cert:\CurrentUser\Root | Out-Null
  }
  $args0 += @('/sha1', $cert.Thumbprint, '/s', 'My')
}
try {
  & $signtool.FullName @args0 /tr $TimestampUrl /td SHA256 $File
  if ($LASTEXITCODE) { throw "timestamped signing failed ($LASTEXITCODE)" }
} catch {
  Write-Warning "$($_.Exception.Message) - retrying without a timestamp"
  & $signtool.FullName @args0 $File
  if ($LASTEXITCODE) { throw "signtool failed ($LASTEXITCODE)" }
} finally {
  if ($pfx) { Remove-Item $pfx -Force -ErrorAction SilentlyContinue }
}
$sig = Get-AuthenticodeSignature $File
Write-Host "Signature: $($sig.Status) / signer: $($sig.SignerCertificate.Subject)"
if (-not $sig.SignerCertificate) { throw 'file has no signature after signing' }
