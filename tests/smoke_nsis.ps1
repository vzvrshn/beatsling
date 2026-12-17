param(
    [Parameter(Mandatory=$true)][string]$Installer,
    [Parameter(Mandatory=$true)][string]$BuiltPlugin,
    [Parameter(Mandatory=$true)][string]$Tools
)
$ErrorActionPreference='Stop'
# Compile --test-mode; its installer and Apps entry are limited to this user.
$testRegistry = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\BeatSling.VST3.Test'
$realRegistry = 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\BeatSling.VST3.x64'
if(Test-Path -LiteralPath $testRegistry){throw 'A prior BeatSling test entry remains. Inspect it before retrying.'}
$realBefore = Get-ItemProperty -LiteralPath $realRegistry -ErrorAction SilentlyContinue
$setup=(Resolve-Path -LiteralPath $Installer).Path
if([IO.Path]::GetFileName($setup) -ne 'BeatSling-CustomPath-Test.exe'){throw 'Only run the non-elevated test-mode installer here.'}
$root = Join-Path (Split-Path -Parent $setup) ("Custom VST3 Test " + [guid]::NewGuid().ToString("N"))
$bundle = Join-Path $root 'BeatSling.vst3'
$exercise = Start-Process -FilePath $setup -ArgumentList "/S /D=$root" -Wait -PassThru -WindowStyle Hidden
if($exercise.ExitCode -ne 0){throw "Installer exited with $($exercise.ExitCode)."}
if((Get-ItemProperty -LiteralPath $testRegistry).InstallLocation -ne $root){throw 'Wrong installation destination.'}
if((Get-ItemProperty -LiteralPath $testRegistry).DisplayName -ne "$((Get-Item -LiteralPath $setup).VersionInfo.ProductName) VST3 (x64)"){throw 'Display name does not match setup.'}
$duplicate = $root + ' Duplicate'
$blocked = Start-Process -FilePath $setup -ArgumentList "/S /D=$duplicate" -Wait -PassThru -WindowStyle Hidden
if($blocked.ExitCode -eq 0 -or (Test-Path -LiteralPath $duplicate)){throw 'Installer permitted a second location.'}
if((Get-ItemProperty -LiteralPath $testRegistry).InstallLocation -ne $root){throw 'Duplicate attempt moved the registration.'}
$installedBinary = Join-Path $bundle 'Contents\x86_64-win\BeatSling.vst3'
$expectedBinary = Join-Path $BuiltPlugin 'Contents\x86_64-win\BeatSling.vst3'
if((Get-FileHash -LiteralPath $installedBinary).Hash -ne (Get-FileHash -LiteralPath $expectedBinary).Hash){throw 'Wrong plugin payload.'}
$resources = Join-Path $bundle 'Contents\Resources'
$info = Join-Path $resources 'moduleinfo.json'
$expectedInfo = Join-Path $BuiltPlugin 'Contents\Resources\moduleinfo.json'
if((Get-FileHash -LiteralPath $info).Hash -ne (Get-FileHash -LiteralPath $expectedInfo).Hash){throw 'Wrong VST3 module metadata.'}
$toolsPath = Join-Path $resources 'tools'
$manifest = Get-Content -Raw -LiteralPath (Join-Path $Tools 'manifest.json') | ConvertFrom-Json
foreach($file in $manifest.files){
    $installed = Join-Path $toolsPath $file.file
    if((Get-FileHash -LiteralPath $installed).Hash -ne $file.sha256){throw "Invalid installed runtime $($file.file)."}
}
foreach($name in 'LICENSE','THIRD_PARTY.md','source.zip'){
    if(!(Test-Path -LiteralPath (Join-Path $resources "BeatSling-Licenses\$name") -PathType Leaf)){throw "Missing notice: $name."}
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead((Join-Path $resources 'BeatSling-Licenses\source.zip'))
try {
    foreach($name in 'Source/PluginEditor.cpp','packaging/windows/ClassicUI.nsh','packaging/windows/build_setup.py'){
        if(!$archive.GetEntry("BeatSling/$name")){throw "Missing build source: $name."}
    }
} finally { $archive.Dispose() }
$uninstallPath = Join-Path $resources 'Uninstall BeatSling.exe'
if(!(Test-Path -LiteralPath $uninstallPath -PathType Leaf)){throw 'Uninstaller is missing.'}
# Confirm uninstallation preserves any neighbouring file in a custom shared folder.
$sentinel = Join-Path $root 'keep-me.txt'
Set-Content -LiteralPath $sentinel 'Not a BeatSling file.'
$uninstaller = Start-Process -FilePath $uninstallPath -ArgumentList '/S' -Wait -PassThru -WindowStyle Hidden
if($uninstaller.ExitCode -ne 0){throw "Uninstaller exited with $($uninstaller.ExitCode)."}
for($i=0; $i -lt 100 -and (Test-Path -LiteralPath $testRegistry); $i++){Start-Sleep -Milliseconds 100}
if(Test-Path -LiteralPath $testRegistry){throw 'Uninstaller did not remove the test registry entry.'}
if(Test-Path -LiteralPath $bundle){throw 'Uninstaller did not remove the plugin bundle.'}
if(!(Test-Path -LiteralPath $sentinel)){throw 'Uninstaller removed a neighbouring file.'}
$realAfter = Get-ItemProperty -LiteralPath $realRegistry -ErrorAction SilentlyContinue
if($realAfter.InstallLocation -ne $realBefore.InstallLocation){throw 'Live installation changed during test.'}
Remove-Item -LiteralPath $sentinel
Remove-Item -LiteralPath $root
Write-Output 'PASS: custom destination with spaces, display name, duplicate guard, VST3 and metadata hashes, runtime manifest, source and notices, uninstall, neighbouring file preserved, live installation untouched.'
