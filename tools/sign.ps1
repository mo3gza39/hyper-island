<# Creates (once) a self-signed code-signing cert in CurrentUser\My and signs a file with a timestamp.
   The private key is NON-EXPORTABLE and lives only in the cert store, so there is no PFX and no password.
   Signing talks to the timestamp server (the signing machine, not the app, goes online). #>
[CmdletBinding()]
param([Parameter(Mandatory)][string]$File,
      [string]$Subject = 'CN=HyperIslandApp (self-signed)',
      [string]$TimestampUrl = 'http://timestamp.digicert.com',
      [switch]$NewCertificate,
      [switch]$TrustForCurrentUser)
$ErrorActionPreference = 'Stop'
$cert = Get-ChildItem Cert:\CurrentUser\My -CodeSigningCert |
  Where-Object { $_.Subject -eq $Subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date).AddDays(7) } |
  Sort-Object NotAfter -Descending | Select-Object -First 1
if ($NewCertificate -or -not $cert) {
  $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $Subject -KeyAlgorithm RSA -KeyLength 3072 `
    -HashAlgorithm SHA256 -KeyExportPolicy NonExportable -CertStoreLocation Cert:\CurrentUser\My `
    -NotAfter (Get-Date).AddYears(3)
  Write-Host "Created certificate $($cert.Thumbprint)"
}
if ($TrustForCurrentUser) {   # makes 'signtool verify /pa' and file Properties show a valid chain (shows a confirmation dialog)
  $cer = Join-Path $env:TEMP 'HyperIslandApp.cer'; Export-Certificate -Cert $cert -FilePath $cer | Out-Null
  Import-Certificate -FilePath $cer -CertStoreLocation Cert:\CurrentUser\TrustedPublisher | Out-Null
  Import-Certificate -FilePath $cer -CertStoreLocation Cert:\CurrentUser\Root | Out-Null
}
$signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin" -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
  Where-Object { $_.FullName -match '\\x64\\' } | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $signtool) { throw 'signtool.exe not found (install the Windows SDK signing tools)' }
& $signtool.FullName sign /fd SHA256 /sha1 $cert.Thumbprint /s My /tr $TimestampUrl /td SHA256 /d 'HyperIslandApp' $File
if ($LASTEXITCODE) { throw "signtool failed ($LASTEXITCODE)" }
& $signtool.FullName verify /pa /v $File
if ($LASTEXITCODE) { Write-Warning 'Signature present, but the self-signed chain is not trusted on this machine (re-run with -TrustForCurrentUser).' }
