# Writes author.today session cookies to the reader, so the app can start
# already signed in (useful for accounts registered through VK ID, where the
# password is unknown).
#
# How to get the cookie value:
#   1. Open https://author.today in a desktop browser and sign in (VK is fine).
#   2. DevTools (F12) -> Application -> Cookies -> https://author.today
#   3. Copy the "Cookie" request header: right click a request -> Copy -> Copy as cURL
#      and take the "Cookie: ..." part, or copy the values of .AspNetCore.Identity.Application
#
# Usage:
#   .\scripts\import_cookies.ps1 -Cookie ".AspNetCore.Identity.Application=CfDJ8..."
#   .\scripts\import_cookies.ps1 -Cookie "..." -Drive E:
param(
    [Parameter(Mandatory = $true)]
    [string]$Cookie,
    [string]$Drive = ""
)

$ErrorActionPreference = "Stop"

if (-not $Drive) {
    $dev = Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue | Where-Object {
        $_.Root -match '^[A-Za-z]:\\$' -and
        (Test-Path -LiteralPath (Join-Path $_.Root "system\config\global.cfg"))
    } | Select-Object -First 1
    if (-not $dev) {
        Write-Host "PocketBook not found. Connect the reader (PC link) or pass -Drive E:"
        exit 1
    }
    $root = $dev.Root
} else {
    $root = $Drive.TrimEnd('\') + "\"
}

$stateDir = Join-Path $root "system\author.today"
if (-not (Test-Path -LiteralPath $stateDir)) {
    New-Item -ItemType Directory -Path $stateDir -Force | Out-Null
}

# Netscape cookie jar: domain, include-subdomains, path, secure, expires, name, value
$lines = @(
    "# Netscape HTTP Cookie File",
    "# Written by scripts/import_cookies.ps1",
    ""
)
$count = 0
foreach ($pair in $Cookie.Split(";")) {
    $item = $pair.Trim()
    if (-not $item) { continue }
    $eq = $item.IndexOf("=")
    if ($eq -le 0) { continue }
    $name = $item.Substring(0, $eq).Trim()
    $value = $item.Substring($eq + 1).Trim()
    if (-not $name) { continue }
    $lines += (".author.today`tTRUE`t/`tFALSE`t0`t{0}`t{1}" -f $name, $value)
    $count++
}

if ($count -eq 0) {
    Write-Host "No name=value pairs found in -Cookie. Expected something like name=value; name2=value2"
    exit 1
}

$target = Join-Path $stateDir "cookies.txt"
Set-Content -LiteralPath $target -Value $lines -Encoding ascii
Write-Host ("Wrote {0} cookie(s) to {1}" -f $count, $target)
Write-Host "Now unplug the reader, open Author.Today and press 'My library'."
