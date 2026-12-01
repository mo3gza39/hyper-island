param([Parameter(Mandatory)][string]$Exe, [switch]$AddFirewallBlock)
$ErrorActionPreference = 'Stop'
$vsw = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$dumpbin = if (Test-Path $vsw) { & $vsw -latest -products * -find 'VC\Tools\MSVC\**\bin\Hostx64\x64\dumpbin.exe' | Select-Object -Last 1 }
if (-not $dumpbin) { Write-Error 'dumpbin.exe not found'; exit 2 }
$deps = & $dumpbin /dependents $Exe | ForEach-Object { if ($_ -match '^\s+([\w\.-]+\.dll)\s*$') { $Matches[1].ToLower() } }
$banned = '^(ws2_32|wsock32|winhttp|wininet|urlmon|mswsock|dnsapi|httpapi|webservices|rasapi32|wlanapi|netapi32)\.dll$|^api-ms-win-.*(http|sock|inet)'
$badDeps = $deps | Where-Object { $_ -match $banned }
$badSyms = & $dumpbin /imports $Exe | Select-String 'WinHttp|WSAStartup|getaddrinfo|GetAddrInfo|InternetOpen|InternetConnect|URLDownload|HttpSendRequest'
$bytes = [IO.File]::ReadAllBytes($Exe)
$ascii = [Text.Encoding]::ASCII.GetString($bytes); $utf16 = [Text.Encoding]::Unicode.GetString($bytes)
$badStr = @('wttr.in', 'WinHttpOpen') | Where-Object { $ascii.Contains($_) -or $utf16.Contains($_) }
"Imported DLLs: $($deps -join ', ')"
if ($badDeps -or $badSyms -or $badStr) { Write-Error "Networking traces found: $badDeps $badSyms $badStr"; exit 1 }
Write-Host 'OK: no networking DLLs/symbols/strings in the image.'
if ($AddFirewallBlock) {   # belt and braces, needs admin
  New-NetFirewallRule -DisplayName 'HyperIslandApp - block all outbound' -Program (Resolve-Path $Exe).Path `
    -Direction Outbound -Action Block -Profile Any | Out-Null
  Write-Host 'Outbound firewall block rule added.'
}
