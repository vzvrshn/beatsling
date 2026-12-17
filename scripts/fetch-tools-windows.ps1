param([string]$Output = "$PSScriptRoot/../.cache/tools/windows-x64", [string]$Python = 'python')
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Output = [IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Force -Path $Output,(Join-Path $Output 'licenses') | Out-Null
$cache = Join-Path (Split-Path $Output) 'downloads'
New-Item -ItemType Directory -Force -Path $cache | Out-Null
$sources = @{}
function Get-ReleaseAsset([string]$Repository, [string]$Pattern) {
    $release = Invoke-RestMethod -Uri "https://api.github.com/repos/$Repository/releases/latest" -Headers @{'User-Agent'='BeatSling-build'} -TimeoutSec 60
    $asset = @($release.assets | Where-Object name -Match $Pattern)
    if ($asset.Count -ne 1) { throw "Expected exactly one $Pattern asset in $Repository; got $($asset.Count)" }
    $asset = $asset[0]
    if (-not $asset.digest -or -not $asset.digest.StartsWith('sha256:')) { throw "Upstream SHA-256 missing: $Repository/$($asset.name)" }
    $path = Join-Path $cache $asset.name
    $expected = $asset.digest.Substring(7)
    if (-not (Test-Path -LiteralPath $path) -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $expected) {
        Write-Host "Downloading $Repository $($release.tag_name): $($asset.name)"
        Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $path -TimeoutSec 300
    }
    if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $expected) { throw 'Downloaded asset checksum mismatch' }
    return @{Path=$path; Source=$asset.browser_download_url; Version=$release.tag_name; Hash=$expected}
}
function Expand-Checked([string]$Archive, [string]$Destination) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $z = [IO.Compression.ZipFile]::OpenRead($Archive)
    try {
        foreach ($entry in $z.Entries) {
            $resolved = [IO.Path]::GetFullPath((Join-Path $Destination $entry.FullName))
            if (-not $resolved.StartsWith([IO.Path]::GetFullPath($Destination).TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) { throw 'Unsafe ZIP entry' }
        }
    } finally { $z.Dispose() }
    Expand-Archive -LiteralPath $Archive -DestinationPath $Destination -Force
}
$yt = Get-ReleaseAsset 'yt-dlp/yt-dlp' '^yt-dlp\.exe$'
Copy-Item -LiteralPath $yt.Path -Destination (Join-Path $Output 'yt-dlp.exe') -Force
$sources['yt-dlp.exe'] = @{source=$yt.Source;version=$yt.Version;archive_sha256=$yt.Hash}
$quickjs = Get-ReleaseAsset 'quickjs-ng/quickjs' '^qjs-windows-x86_64\.exe$'
Copy-Item -LiteralPath $quickjs.Path -Destination (Join-Path $Output 'qjs.exe') -Force
$sources['qjs.exe'] = @{source=$quickjs.Source;version=$quickjs.Version;archive_sha256=$quickjs.Hash}
$ff = Get-ReleaseAsset 'BtbN/FFmpeg-Builds' '^ffmpeg-master-latest-win64-lgpl\.zip$'
$ffDir = Join-Path $cache 'ffmpeg-windows'
Expand-Checked $ff.Path $ffDir
foreach ($name in @('ffmpeg.exe')) {
    $file = @(Get-ChildItem -LiteralPath $ffDir -Recurse -File -Filter $name)
    if ($file.Count -ne 1) { throw "Ambiguous or missing $name" }
    Copy-Item -LiteralPath $file[0].FullName -Destination $Output -Force
    $sources[$name] = @{source=$ff.Source;version=$ff.Version;archive_sha256=$ff.Hash}
}
foreach ($file in (Get-ChildItem -LiteralPath $ffDir -Recurse -File | Where-Object { $_.Name -match '^(LICENSE|COPYING|README)' })) {
    Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $Output ('licenses/FFmpeg-' + $file.Name)) -Force
}
$licenseUrls = @{
    'yt-dlp.txt'="https://raw.githubusercontent.com/yt-dlp/yt-dlp/$($yt.Version)/LICENSE"
    'yt-dlp-third-party.txt'="https://raw.githubusercontent.com/yt-dlp/yt-dlp/$($yt.Version)/THIRD_PARTY_LICENSES.txt"
    'quickjs.txt'="https://raw.githubusercontent.com/quickjs-ng/quickjs/$($quickjs.Version)/LICENSE"
    'gpl-3.0.txt'='https://www.gnu.org/licenses/gpl-3.0.txt'
    'lgpl-3.0.txt'='https://www.gnu.org/licenses/lgpl-3.0.txt'
}
foreach ($name in $licenseUrls.Keys) { Invoke-WebRequest -Uri $licenseUrls[$name] -OutFile (Join-Path $Output "licenses/$name") -TimeoutSec 60 }
& (Join-Path $Output 'ffmpeg.exe') -L 2> (Join-Path $Output 'licenses/ffmpeg-build.txt')
$llvmFolders = @(Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot '../.tooling/llvm') -Directory -ErrorAction SilentlyContinue)
if ($llvmFolders.Count -gt 0) {
    $llvmRoot = $llvmFolders[0].FullName
    Copy-Item -LiteralPath (Join-Path $llvmRoot 'LICENSE.TXT') -Destination (Join-Path $Output 'licenses/LLVM-runtime.txt') -Force
    foreach ($notice in (Get-ChildItem -LiteralPath (Join-Path $llvmRoot 'x86_64-w64-mingw32/share/mingw32') -File -Filter 'COPYING*')) {
        Copy-Item -LiteralPath $notice.FullName -Destination (Join-Path $Output ('licenses/' + $notice.Name)) -Force
    }
}
$sources['default'] = @{source='See licenses/sources.json and THIRD_PARTY.md';version='bundled notices'}
$sources | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $Output 'licenses/sources.json') -Encoding utf8
Push-Location (Join-Path $PSScriptRoot '..')
try { & $Python -m scripts.write_manifest $Output windows-x64; if ($LASTEXITCODE -ne 0) { throw 'Runtime verification failed' } } finally { Pop-Location }
Write-Host "Verified tools: $Output"
