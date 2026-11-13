# Installs build\author.today.app onto a PocketBook connected via USB.
#
# Usage:
#   .\scripts\install.ps1            # find the device automatically
#   .\scripts\install.ps1 -Drive E:  # use a specific drive letter
#   .\scripts\install.ps1 -Run       # copy and print the next steps
param(
    [string]$Drive = "",
    [string]$Build = "$PSScriptRoot\..\build\author.today.app",
    [switch]$Run
)

$ErrorActionPreference = "Stop"
$app = Resolve-Path $Build -ErrorAction SilentlyContinue
if (-not $app) {
    throw "Сначала соберите приложение: bash scripts/build.sh (в WSL). Ожидался файл: $Build"
}
Write-Host "Пакет: $app ($([math]::Round((Get-Item $app).Length / 1KB, 1)) KB)"

function Find-Device {
    Get-PSDrive -PSProvider FileSystem | Where-Object {
        $_.Root -match '^[A-Za-z]:\\$' -and (Test-Path (Join-Path $_.Root "applications")) -and
        ((Test-Path (Join-Path $_.Root "system")) -or (Test-Path (Join-Path $_.Root "Books")))
    } | Select-Object -First 1
}

if ($Drive) {
    $root = $Drive.TrimEnd('\') + "\"
    if (-not (Test-Path $root)) { throw "Диск $Drive не найден" }
} else {
    $dev = Find-Device
    if (-not $dev) {
        throw "PocketBook не найден. Подключите ридер по USB, выберите режим «Связь с ПК» и укажите диск вручную: -Drive E:"
    }
    $root = $dev.Root
}
Write-Host "Устройство: $root"

$apps = Join-Path $root "applications"
if (-not (Test-Path $apps)) { New-Item -ItemType Directory -Path $apps | Out-Null }

$target = Join-Path $apps "author.today.app"
Copy-Item $app $target -Force
Write-Host "Скопировано: $target"

if ($Run) {
    Write-Host @"

Дальше на ридере:
  1. Отключите кабель (или «Безопасное извлечение»).
  2. Меню -> Приложения -> Author.Today.
  3. Войдите тем же e-mail/паролем, что на сайте.
  4. «Моя библиотека» -> выберите книгу -> она скачается в Books/AuthorToday и откроется.

Логи: $root\system\author.today\debug.log
"@
}
