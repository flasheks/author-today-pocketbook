#!/usr/bin/env python3
"""Keep the release key folder out of git; release.ps1 uses it when present."""
import io

ROOT = "/mnt/d/ProgLang/pocketbook"

gitignore = io.open(ROOT + "/.gitignore", encoding="utf-8").read()
if "/keys/" not in gitignore:
    gitignore = gitignore.rstrip("\n") + "\n\n# release signing key - never commit\n/keys/\n"
    io.open(ROOT + "/.gitignore", "w", encoding="utf-8").write(gitignore)
    print(".gitignore: /keys/ added")

script = io.open(ROOT + "/scripts/release.ps1", encoding="utf-8").read()
old = '''    [string]$KeyPath = "C:\\Users\\usr\\.author-today-release\\release-private.pem",'''
new = '''    [string]$KeyPath = "",'''
if old in script:
    script = script.replace(old, new)
    anchor = '''if (-not (Test-Path $KeyPath)) {'''
    add = '''if (-not $KeyPath) {
    # Prefer the copy kept inside the project (keys/, ignored by git).
    $local = Join-Path $root "keys\\release-private.pem"
    $profile = "C:\\Users\\usr\\.author-today-release\\release-private.pem"
    $KeyPath = if (Test-Path $local) { $local } else { $profile }
}

if (-not (Test-Path $KeyPath)) {'''
    if anchor not in script:
        raise SystemExit("KeyPath check not found")
    script = script.replace(anchor, add, 1)
    io.open(ROOT + "/scripts/release.ps1", "w", encoding="utf-8").write(script)
    print("release.ps1: uses keys/release-private.pem when present")
else:
    print("release.ps1 already updated")
