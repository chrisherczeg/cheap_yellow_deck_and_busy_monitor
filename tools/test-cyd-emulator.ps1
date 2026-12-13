[CmdletBinding()]
param(
    [Parameter()]
    [string]$Launcher = ".cydemu\portable\cydemu.cmd",

    [Parameter()]
    [string]$ScreenshotPath = ".pio\build\cyd-emulator\screen.png"
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Set-Location $repositoryRoot

$resolvedLauncher = if (Test-Path $Launcher) {
    (Resolve-Path $Launcher).Path
} else {
    $found = Get-ChildItem ".cydemu" -Filter "cydemu.cmd" -Recurse -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($null -eq $found) {
        throw "Emulator launcher not found. Run tools\run-cyd-emulator.ps1 first."
    }
    $found.FullName
}

& $resolvedLauncher --instance cyd-deck screenshot $ScreenshotPath --scale 1 --settle 500
& $resolvedLauncher --instance cyd-deck tap 240 160
& $resolvedLauncher --instance cyd-deck wait 400
& $resolvedLauncher --instance cyd-deck screenshot $ScreenshotPath --scale 1 --settle 500
& $resolvedLauncher --instance cyd-deck tap 35 35
& $resolvedLauncher --instance cyd-deck wait 100
& $resolvedLauncher --instance cyd-deck serial --tail 20

Write-Host "Final emulator screenshot: $ScreenshotPath"
