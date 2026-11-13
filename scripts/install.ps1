# Installs build\author.today.app onto a PocketBook connected via USB.
#
# The file is intentionally ASCII-only: Windows PowerShell 5.1 reads UTF-8 files
# without a BOM as ANSI and fails to parse non-ASCII text.
#
# Usage:
#   .\scripts\install.ps1                 # find the device automatically
#   .\scripts\install.ps1 -Drive E:       # use a specific drive letter
#   .\scripts\install.ps1 -Run            # copy and print the next steps
param(
    [string]$Drive = "",
    [string]$Build = "",
    [switch]$Run,
    [switch]$Force
)

$ErrorActionPreference = "Stop"

if (-not $Build) {
    $here = Split-Path -Parent $MyInvocation.MyCommand.Path
    $Build = Join-Path (Split-Path -Parent $here) "build\author.today.app"
}

if (-not (Test-Path -LiteralPath $Build)) {
    Write-Host "Build not found: $Build"
    Write-Host "Build it first (WSL): wsl -e bash /mnt/d/ProgLang/pocketbook/scripts/build.sh"
    exit 1
}

$app = Get-Item -LiteralPath $Build
Write-Host ("Package: {0} ({1:N1} KB)" -f $app.FullName, ($app.Length / 1KB))

function Find-Device {
    Get-PSDrive -PSProvider FileSystem -ErrorAction SilentlyContinue | Where-Object {
        $_.Root -match '^[A-Za-z]:\\$' -and
        (Test-Path -LiteralPath (Join-Path $_.Root "applications")) -and
        ((Test-Path -LiteralPath (Join-Path $_.Root "system")) -or
         (Test-Path -LiteralPath (Join-Path $_.Root "Books")))
    } | Select-Object -First 1
}

if ($Drive) {
    $root = $Drive.TrimEnd('\') + "\"
    if (-not (Test-Path -LiteralPath $root)) {
        Write-Host "Drive not found: $Drive"
        exit 1
    }
} else {
    $dev = Find-Device
    if (-not $dev) {
        Write-Host "PocketBook not found."
        Write-Host "Connect the reader by USB, choose 'PC link' on its screen,"
        Write-Host "or pass the drive explicitly:  .\scripts\install.ps1 -Drive E: -Run"
        exit 1
    }
    $root = $dev.Root
}
Write-Host "Device root: $root"

# Refuse to create folders on a random drive (a mapped network share, an external HDD):
# a PocketBook root has applications + system/config with firmware settings.
$looksLikeDevice = (Test-Path -LiteralPath (Join-Path $root "applications")) -and
                   ((Test-Path -LiteralPath (Join-Path $root "system\config\global.cfg")) -or
                    (Test-Path -LiteralPath (Join-Path $root "system\bin")))
if (-not $looksLikeDevice) {
    if (-not $Force) {
        Write-Host "This does not look like a PocketBook root (expected applications\ + system\config)."
        Write-Host "Nothing was changed. If you are sure, repeat with -Force."
        exit 1
    }
    Write-Host "Warning: not a usual PocketBook layout, continuing because -Force was given."
}

$apps = Join-Path $root "applications"
if (-not (Test-Path -LiteralPath $apps)) {
    New-Item -ItemType Directory -Path $apps | Out-Null
    Write-Host "Created: $apps"
}

$target = Join-Path $apps "author.today.app"

if ((Test-Path -LiteralPath $target) -and -not $Force) {
    $existing = Get-Item -LiteralPath $target
    if ($existing.Length -eq $app.Length) {
        Write-Host "Already installed with the same size: $target"
        Write-Host "Use -Force to overwrite anyway."
        exit 0
    }
}

try {
    Copy-Item -LiteralPath $app.FullName -Destination $target -Force
} catch {
    Write-Host "Copy failed: $($_.Exception.Message)"
    Write-Host "Close any app that may hold the file and try again."
    exit 1
}
Write-Host "Copied to: $target"

# Portable build: ship our own libssl/libcrypto, because firmware 6.10 does not
# necessarily provide the versions the older SDK links against. The binary has
# rpath /mnt/ext1/system/lib/author.today.
$libsSrc = Join-Path (Split-Path -Parent $app.FullName) "portable-libs"
if (Test-Path -LiteralPath $libsSrc) {
    $libsDst = Join-Path $root "system\lib\author.today"
    if (-not (Test-Path -LiteralPath $libsDst)) {
        New-Item -ItemType Directory -Path $libsDst -Force | Out-Null
    }
    $libFiles = Get-ChildItem -LiteralPath $libsSrc -Filter "*.so*" -File
    foreach ($lib in $libFiles) {
        Copy-Item -LiteralPath $lib.FullName -Destination (Join-Path $libsDst $lib.Name) -Force
    }
    Write-Host ("Libraries copied: {0} file(s) -> {1}" -f $libFiles.Count, $libsDst)
} else {
    Write-Host "No portable-libs folder; the app will use the firmware's libraries."
}

if ($Run) {
    Write-Host ""
    Write-Host "On the reader:"
    Write-Host "  1. Unplug the cable (or eject safely)."
    Write-Host "  2. Open the app list and start 'Author.Today' (reboot if it is not listed yet)."
    Write-Host "  3. Sign in with your author.today e-mail and password."
    Write-Host "  4. Open the library and tap a book: it downloads and offers to open."
    Write-Host ""
    Write-Host "Diagnostics: inside the app, the 'Diagnostics' screen has a network check."
    Write-Host "Log file: $root\system\author.today\debug.log"
}
exit 0
