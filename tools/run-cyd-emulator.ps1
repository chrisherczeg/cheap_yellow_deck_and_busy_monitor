[CmdletBinding()]
param(
    [Parameter()]
    [string]$ElfPath = ".pio\build\cyd-emulator\firmware.elf",

    [Parameter()]
    [string]$Environment = "cyd-emulator",

    [Parameter()]
    [string]$EmulatorVersion = "v0.1.0",

    [Parameter()]
    [switch]$Erase
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Set-Location $repositoryRoot

if ($env:OS -ne "Windows_NT") {
    throw "CYD-Emulator's QEMU core is currently Windows 64-bit only. Run this script on Windows."
}

if (-not (Get-Command "pio" -ErrorAction SilentlyContinue)) {
    throw "PlatformIO is required. Install it and ensure 'pio' is on PATH."
}

Write-Host "Building emulator firmware..." -ForegroundColor Cyan
& pio run -e $Environment
if ($LASTEXITCODE -ne 0) {
    throw "PlatformIO build failed."
}

$resolvedElf = (Resolve-Path $ElfPath).Path
$buildDirectory = Split-Path $resolvedElf -Parent
$requiredImages = @("firmware.bin", "bootloader.bin", "partitions.bin")
foreach ($image in $requiredImages) {
    $imagePath = Join-Path $buildDirectory $image
    if (-not (Test-Path $imagePath)) {
        throw "Missing $image next to $resolvedElf. Build the cyd-emulator PlatformIO environment first."
    }
}

$emulatorDirectory = Join-Path $repositoryRoot ".cydemu\portable"
$launcher = Join-Path $emulatorDirectory "cydemu.cmd"
if (-not (Test-Path $launcher)) {
    $cacheDirectory = Split-Path $emulatorDirectory -Parent
    New-Item -ItemType Directory -Force -Path $cacheDirectory | Out-Null
    $archive = Join-Path $cacheDirectory "cydemu-$EmulatorVersion.zip"
    $url = "https://github.com/Wontfallo/CYD-Emulator/releases/download/$EmulatorVersion/cydemu-portable-win64-$EmulatorVersion.zip"

    if (-not (Test-Path $archive)) {
        Write-Host "Downloading CYD-Emulator $EmulatorVersion..." -ForegroundColor Cyan
        Invoke-WebRequest -Uri $url -OutFile $archive
    }

    Write-Host "Installing local emulator copy..." -ForegroundColor Cyan
    Expand-Archive -Path $archive -DestinationPath $emulatorDirectory -Force
    $nestedLauncher = Get-ChildItem $emulatorDirectory -Filter "cydemu.cmd" -Recurse | Select-Object -First 1
    if ($null -eq $nestedLauncher) {
        throw "The downloaded archive did not contain cydemu.cmd."
    }
    $emulatorDirectory = $nestedLauncher.Directory.FullName
    $launcher = $nestedLauncher.FullName
}

Write-Host "Flashing $resolvedElf's matching boot, partition, and app images..." -ForegroundColor Cyan
if ($Erase) {
    & $launcher --instance cyd-deck flash $buildDirectory --board esp32-2432s028r --erase
} else {
    & $launcher --instance cyd-deck flash $buildDirectory --board esp32-2432s028r
}
if ($LASTEXITCODE -ne 0) {
    throw "CYD-Emulator flash failed."
}

& $launcher --instance cyd-deck view
