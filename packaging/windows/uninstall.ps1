$ErrorActionPreference = 'Stop'
$targets = @(
    @{ Root = (Join-Path $env:LOCALAPPDATA 'Programs/Common/VST3'); Name = 'BeatSling.vst3' },
    @{ Root = (Join-Path $env:APPDATA 'BeatSling'); Name = 'tools' }
)
foreach ($entry in $targets) {
    $safeRoot = [IO.Path]::GetFullPath($entry.Root).TrimEnd('\')
    $target = [IO.Path]::GetFullPath((Join-Path $safeRoot $entry.Name))
    if (-not $target.StartsWith($safeRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) { throw 'Unsafe uninstall path' }
    if (Test-Path -LiteralPath $target) {
        $item = Get-Item -LiteralPath $target -Force
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Refusing to remove a linked directory' }
        Remove-Item -LiteralPath $target -Recurse -Force
    }
}
Write-Host 'Removed BeatSling plugin and tools. Downloaded audio was kept.'
