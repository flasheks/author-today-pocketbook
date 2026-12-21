param(
    [Parameter(Mandatory=$true)][string]$Version,
    [string]$Notes = "",
    [string]$KeyPath = "",
    [switch]$SkipPush
)

# Builds the portable release, signs the binary with the release key, writes latest.json
# and publishes a GitHub release with three assets: author.today.app, .sig, latest.json.
#
# The app checks https://github.com/flasheks/author-today-pocketbook/releases/latest/download/latest.json
# and verifies the RSA-SHA256 signature of the binary before replacing itself.
# Usage:  .\scripts\release.ps1 -Version 1.3 -Notes "Что нового"

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root

$repo = "flasheks/author-today-pocketbook"
$outDir = Join-Path $root "build\release"
if (Test-Path $outDir) { Remove-Item $outDir -Recurse -Force }
New-Item -ItemType Directory -Path $outDir -Force | Out-Null

if (-not $KeyPath) {
    # Prefer the copy kept inside the project (keys/, ignored by git).
    $local = Join-Path $root "keys\release-private.pem"
    $profile = "C:\Users\usr\.author-today-release\release-private.pem"
    $KeyPath = if (Test-Path $local) { $local } else { $profile }
}

if (-not (Test-Path $KeyPath)) {
    throw "release key not found: $KeyPath (it is kept outside the repository)"
}

# Native tools (git/gh/wsl) write progress to stderr; with ErrorActionPreference=Stop that
# would abort the script. This helper runs one native command and returns its exit code.
function Invoke-Native {
    param([scriptblock]$Block)
    $prev = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $script:lastNativeOutput = @()
    try {
        $script:lastNativeOutput = & $Block 2>&1 | ForEach-Object { "$_" }
        $code = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $prev
    }
    if ($code -ne 0 -and $script:lastNativeOutput) {
        $script:lastNativeOutput | Select-Object -Last 6 | ForEach-Object { Write-Host "   $_" }
    }
    return $code
}

Write-Host ">> building portable release"
$code = Invoke-Native { wsl -e bash -c "cd /mnt/d/ProgLang/pocketbook && PORTABLE=1 OUT=/mnt/d/ProgLang/pocketbook/build/author.today.portable.app bash scripts/build.sh > /home/usr/release-build.log 2>&1" }
if ($code -ne 0) { throw "portable build failed (see /home/usr/release-build.log)" }
$app = Join-Path $root "build\author.today.portable.app"
if (-not (Test-Path $app)) { throw "build output missing: $app" }

Copy-Item $app (Join-Path $outDir "author.today.bin") -Force

Write-Host ">> signing"
# Any drive letter: C:\... -> /mnt/c/...
$keyFull = (Resolve-Path $KeyPath).Path
$keyWsl = if ($keyFull -match '^([A-Za-z]):\\(.*)$') {
    "/mnt/" + $Matches[1].ToLower() + "/" + ($Matches[2] -replace '\\', '/')
} else {
    ($keyFull -replace '\\', '/')
}
Write-Host "   key: $keyWsl"
$outWsl = "/mnt/d/ProgLang/pocketbook/build/release"
$code = Invoke-Native { wsl -e bash -c "cd $outWsl && openssl dgst -sha256 -sign '$keyWsl' -out author.today.bin.sig author.today.bin" }
if ($code -ne 0) { throw "signing failed" }

$sha = (Get-FileHash (Join-Path $outDir "author.today.bin") -Algorithm SHA256).Hash.ToLower()
$size = (Get-Item (Join-Path $outDir "author.today.bin")).Length
$notesJson = ($Notes -replace '\\', '\\' -replace '"', '\"' -replace "`r?`n", '\n')
$manifest = @"
{
  "version": "$Version",
  "url": "author.today.bin",
  "sig": "author.today.bin.sig",
  "sha256": "$sha",
  "size": $size,
  "notes": "$notesJson"
}
"@
[IO.File]::WriteAllText((Join-Path $outDir "latest.json"), $manifest, (New-Object System.Text.UTF8Encoding($false)))
Write-Host ">> manifest: version $Version, $size bytes, sha $($sha.Substring(0,16))..."

$tag = "v$Version"
$notesText = if ($Notes) { $Notes } else { "Author.Today $Version" }
[IO.File]::WriteAllText((Join-Path $outDir "release-notes.md"), $notesText, (New-Object System.Text.UTF8Encoding($false)))

if (-not $SkipPush) {
    Write-Host ">> pushing the repository"
    $code = Invoke-Native { git push origin HEAD }
    if ($code -ne 0) { throw "git push failed" }

    Write-Host ">> creating GitHub release $tag"
    $code = Invoke-Native { gh release view $tag --repo $repo }
    if ($code -eq 0) {
        $code = Invoke-Native { gh release delete $tag --repo $repo --yes }
        Invoke-Native { git tag -d $tag } | Out-Null
    }
    $files = @(
        (Join-Path $outDir "author.today.bin"),
        (Join-Path $outDir "author.today.bin.sig"),
        (Join-Path $outDir "latest.json")
    )
    $code = Invoke-Native { gh release create $tag @files --repo $repo --title "Author.Today $Version" --notes-file (Join-Path $outDir "release-notes.md") }
    if ($code -ne 0) { throw "gh release create failed" }
    Write-Host ">> released https://github.com/$repo/releases/tag/$tag"
}
else {
    Write-Host ">> dry run: artifacts in $outDir"
}
