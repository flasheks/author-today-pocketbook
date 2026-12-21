#!/usr/bin/env python3
"""Release script: show native command output on failure."""
import io

PATH = "/mnt/d/ProgLang/pocketbook/scripts/release.ps1"
text = io.open(PATH, encoding="utf-8").read()

old = '''function Invoke-Native {
    param([scriptblock]$Block)
    $prev = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        & $Block 2>&1 | Out-Null
        $code = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $prev
    }
    return $code
}'''
new = '''function Invoke-Native {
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
}'''
if old not in text:
    raise SystemExit("Invoke-Native not found")
text = text.replace(old, new)
io.open(PATH, "w", encoding="utf-8").write(text)
print("release.ps1: failure output shown")
