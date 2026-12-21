param(
    [Parameter(Mandatory=$true)][string]$Version,
    [string]$Notes = "",
    [string]$KeyPath = "C:\Users\usr\.author-today-release\release-private.pem",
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

if (-not (Test-Path $KeyPath)) {
    throw "release key not found: $KeyPath (it is kept outside the repository)"
}

Write-Host ">> building portable release"
wsl -e bash -c "cd /mnt/d/ProgLang/pocketbook && PORTABLE=1 OUT=/mnt/d/ProgLang/pocketbook/build/author.today.portable.app bash scripts/build.sh > /home/usr/release-build.log 2>&1; echo rc=`$?"
if ($LASTEXITCODE -ne 0) { throw "portable build failed (see /home/usr/release-build.log)" }
$app = Join-Path $root "build\author.today.portable.app"
if (-not (Test-Path $app)) { throw "build output missing: $app" }

Copy-Item $app (Join-Path $outDir "author.today.app") -Force

Write-Host ">> signing"
$keyWsl = "/mnt/c/" + ($KeyPath -replace '^C:\\', '' -replace '\\', '/')
$outWsl = "/mnt/d/ProgLang/pocketbook/build/release"
wsl -e bash -c "cd $outWsl && openssl dgst -sha256 -sign '$keyWsl' -out author.today.app.sig author.today.app && echo signed"
if ($LASTEXITCODE -ne 0) { throw "signing failed" }

$sha = (Get-FileHash (Join-Path $outDir "author.today.app") -Algorithm SHA256).Hash.ToLower()
$size = (Get-Item (Join-Path $outDir "author.today.app")).Length
$notesJson = ($Notes -replace '\\', '\\' -replace '"', '\"' -replace "`r?`n", '\n')
$manifest = @"
{
  "version": "$Version",
  "url": "author.today.app",
  "sig": "author.today.app.sig",
  "sha256": "$sha",
  "size": $size,
  "notes": "$notesJson"
}
"@
[IO.File]::WriteAllText((Join-Path $outDir "latest.json"), $manifest, (New-Object System.Text.UTF8Encoding($false)))
Write-Host ">> manifest: version $Version, $size bytes, sha $($sha.Substring(0,16))..."

$tag = "v$Version"
if (Test-Path (Join-Path $outDir "release-notes.md")) { Remove-Item (Join-Path $outDir "release-notes.md") -Force }
$notesText = if ($Notes) { $Notes } else { "Author.Today $Version" }
[IO.File]::WriteAllText((Join-Path $outDir "release-notes.md"), $notesText, (New-Object System.Text.UTF8Encoding($false)))

if (-not $SkipPush) {
    Write-Host ">> pushing the repository"
    git push origin HEAD 2>&1 | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "git push failed" }

    Write-Host ">> creating GitHub release $tag"
    $existing = gh release view $tag --repo $repo 2>$null
    if ($LASTEXITCODE -eq 0) {
        gh release delete $tag --repo $repo --yes 2>&1 | Out-Null
        git tag -d $tag 2>$null | Out-Null
    }
    $files = @(
        (Join-Path $outDir "author.today.app"),
        (Join-Path $outDir "author.today.app.sig"),
        (Join-Path $outDir "latest.json")
    )
    gh release create $tag @files --repo $repo --title "Author.Today $Version" `
        --notes-file (Join-Path $outDir "release-notes.md")
    if ($LASTEXITCODE -ne 0) { throw "gh release create failed" }
    Write-Host ">> released https://github.com/$repo/releases/tag/$tag"
}
else {
    Write-Host ">> dry run: artifacts in $outDir"
}
