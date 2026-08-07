# Install the GuitarMan RAM app on MAIN's SD card. This never writes DISPLAY
# QSPI flash; the recovery loader launches the app from /apps/.
#
# Usage: powershell -File tools/flash.ps1
param(
    [string]$Uf2 = "C:/buildfiles/guitarman/guitarman.uf2"
)
$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$Installer = Join-Path $RepoRoot "wilibsp/tools/fw.py"
foreach ($p in @($Installer, $Uf2)) {
    if (-not (Test-Path $p)) { throw "Missing: $p" }
}

python $Installer install-app $Uf2
if ($LASTEXITCODE -ne 0) { throw "app install failed ($LASTEXITCODE)" }
Write-Host "Installed app -> $Uf2"
