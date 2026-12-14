param(
    [string]$ActionsFile = "companion-actions.windows.local.json",
    [ValidatePattern('^(?:[01][0-9]|2[0-3]):[0-5][0-9]$')]
    [string]$QuietStart = "22:00",
    [ValidatePattern('^(?:[01][0-9]|2[0-3]):[0-5][0-9]$')]
    [string]$QuietEnd = "07:00",
    [ValidateRange(1, 3600)]
    [int]$WakeSeconds = 120
)

$ErrorActionPreference = "Stop"
$project = Split-Path -Parent $PSScriptRoot
$python = Join-Path $project ".venv\Scripts\pythonw.exe"
if (-not [IO.Path]::IsPathRooted($ActionsFile)) {
    $ActionsFile = Join-Path $project $ActionsFile
}
foreach ($required in @($python, $ActionsFile, (Join-Path $project "windows-apps.local.json"))) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Required file is missing: $required"
    }
}
$ActionsFile = (Resolve-Path -LiteralPath $ActionsFile).Path
$logs = Join-Path $project ".pio"
New-Item -ItemType Directory -Force $logs | Out-Null
$path = Join-Path ([Environment]::GetFolderPath("Startup")) "CYD Desk Companion.lnk"
$shell = New-Object -ComObject WScript.Shell
if (Test-Path -LiteralPath $path) {
    $existing = $shell.CreateShortcut($path)
    if ($existing.TargetPath -ne $python) {
        throw "An unrelated startup shortcut already uses this name: $path"
    }
}
$shortcut = $shell.CreateShortcut($path)
$shortcut.TargetPath = $python
$shortcut.Arguments = '"{0}" --actions "{1}" --log-file "{2}" --quiet-start {3} --quiet-end {4} --wake-seconds {5}' -f `
    (Join-Path $project "companion.py"), $ActionsFile, (Join-Path $logs "companion-windows.log"), `
    $QuietStart, $QuietEnd, $WakeSeconds
$shortcut.WorkingDirectory = $project
$shortcut.Description = "CYD app companion and quiet hours"
$shortcut.WindowStyle = 7
$shortcut.Save()
Write-Output "Installed sign-in shortcut: $path"
