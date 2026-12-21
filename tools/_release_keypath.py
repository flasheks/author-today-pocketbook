#!/usr/bin/env python3
"""release.ps1: convert any drive letter to a WSL path for the signing key."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/scripts/release.ps1"
text = io.open(PATH, encoding="utf-8").read()

old = '''Write-Host ">> signing"
$keyWsl = "/mnt/c/" + ($KeyPath -replace '^C:\\\\', '' -replace '\\\\', '/')'''
new = '''Write-Host ">> signing"
# Any drive letter: C:\\... -> /mnt/c/...
$keyFull = (Resolve-Path $KeyPath).Path
$keyWsl = if ($keyFull -match '^([A-Za-z]):\\\\(.*)$') {
    "/mnt/" + $Matches[1].ToLower() + "/" + ($Matches[2] -replace '\\\\', '/')
} else {
    ($keyFull -replace '\\\\', '/')
}
Write-Host "   key: $keyWsl"'''
if old not in text:
    raise SystemExit("signing block not found")
text = text.replace(old, new)
io.open(PATH, "w", encoding="utf-8").write(text)
print("release.ps1: wsl path conversion fixed")
