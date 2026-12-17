$ErrorActionPreference = 'Stop'
$sourceRoot = $PSScriptRoot
$vstRoot = Join-Path $env:LOCALAPPDATA 'Programs/Common/VST3'
$toolsRoot = Join-Path $env:APPDATA 'BeatSling'
if (-not (Test-Path -LiteralPath (Join-Path $sourceRoot 'BeatSling.vst3/Contents/x86_64-win/BeatSling.vst3'))) { throw 'Compiled VST3 is missing. Extract the entire ZIP first.' }
foreach ($toolName in @('yt-dlp.exe','ffmpeg.exe','qjs.exe','manifest.json')) {
    if (-not (Test-Path -LiteralPath (Join-Path $sourceRoot "tools/$toolName"))) { throw "Missing bundled tool: $toolName" }
}
New-Item -ItemType Directory -Force -Path $vstRoot,$toolsRoot | Out-Null
# Copy without deleting: a failed update must not erase the existing installation.
Copy-Item -LiteralPath (Join-Path $sourceRoot 'BeatSling.vst3') -Destination $vstRoot -Recurse -Force
Copy-Item -LiteralPath (Join-Path $sourceRoot 'tools') -Destination $toolsRoot -Recurse -Force
Write-Host "Installed BeatSling. VST3 folder: $vstRoot"
Write-Host 'Restart the DAW and rescan plugins. Add the displayed VST3 folder if needed.'
