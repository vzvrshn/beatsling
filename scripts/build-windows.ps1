param([string]$BuildDirectory = 'build-windows', [switch]$PortableLLVM)
$ErrorActionPreference = 'Stop'
$sourceRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
if ($sourceRoot -match '[^\x00-\x7f]') {
    # JUCE 7's console helper reads argv as ASCII. Native plugin paths use UTF-16.
    if (-not ('BeatSlingBuildPath' -as [type])) {
        Add-Type -TypeDefinition 'using System; using System.Text; using System.Runtime.InteropServices; public static class BeatSlingBuildPath { [DllImport("kernel32.dll", CharSet=CharSet.Unicode)] public static extern uint GetShortPathName(string path, StringBuilder output, uint length); }'
    }
    $buffer = New-Object Text.StringBuilder 4096
    $length = [BeatSlingBuildPath]::GetShortPathName($sourceRoot,$buffer,4096)
    if ($length -eq 0 -or $buffer.ToString() -match '[^\x00-\x7f]') { throw 'Build from a path containing only ASCII characters (JUCE helper limitation).' }
    $sourceRoot = $buffer.ToString()
}
Push-Location -LiteralPath $sourceRoot
try {
    $cmake = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmake) { $cmake = $cmake.Source } else { $cmake = (Get-ChildItem -LiteralPath '.tooling/cmake' -Recurse -Filter cmake.exe | Select-Object -First 1).FullName }
    if (-not $cmake) { throw 'CMake 3.22+ is required for development' }
    $buildRoot = Join-Path $sourceRoot $BuildDirectory
    $options = @('-S',$sourceRoot,'-B',$buildRoot,'-DCMAKE_BUILD_TYPE=Release')
    if ($PortableLLVM) {
        $compilerFolder = (Get-ChildItem -LiteralPath '.tooling/llvm' -Directory | Select-Object -First 1).Name
        $compilerBin = Join-Path $sourceRoot ('.tooling/llvm/' + $compilerFolder + '/bin')
        $env:PATH = $compilerBin + ';' + (Join-Path $PWD '.tooling/ninja') + ';' + $env:PATH
        $options += @('-G','Ninja',"-DCMAKE_C_COMPILER=$compilerBin/clang.exe","-DCMAKE_CXX_COMPILER=$compilerBin/clang++.exe")
    } else { $options += @('-G','Visual Studio 17 2022','-A','x64') }
    & $cmake @options
    if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }
    & $cmake --build $buildRoot --config Release --parallel 4
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
    $ctest = Join-Path (Split-Path $cmake) 'ctest.exe'
    & $ctest --test-dir $buildRoot -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
} finally { Pop-Location }
