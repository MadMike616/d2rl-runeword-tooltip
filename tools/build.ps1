param(
    [Parameter(Mandatory=$true)][string]$BuildDirectory,
    [Parameter(Mandatory=$true)][string]$SdkDirectory,
    [Parameter(Mandatory=$true)][string]$VsDevCmd,
    [string]$TestTxtDirectory
)
$ErrorActionPreference='Stop'
$sourceRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$buildRoot=[IO.Path]::GetFullPath($BuildDirectory)
$sdkRoot=[IO.Path]::GetFullPath($SdkDirectory)
if($buildRoot -eq $sourceRoot -or $buildRoot.StartsWith($sourceRoot+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)){throw 'Build outside source.'}
if(!(Test-Path -LiteralPath $VsDevCmd) -or !(Test-Path -LiteralPath "$sdkRoot/include/D2RLPlugin/api.h")){throw 'SDK/toolchain missing.'}
New-Item -ItemType Directory -Force -Path $buildRoot | Out-Null
$common="/nologo /std:c++20 /W4 /WX /permissive- /EHsc /utf-8 /O2 /Ob2 /DNDEBUG /MT /Brepro /I`"$sdkRoot\include`""
$testArguments=if($TestTxtDirectory){'"'+[IO.Path]::GetFullPath($TestTxtDirectory)+'"'}else{''}
$batch=@"
@echo off
setlocal
call "$VsDevCmd" -no_logo -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
cd /d "$sourceRoot\src"
cl.exe $common /c plugin.cpp /Fo"$buildRoot\plugin.obj"
if errorlevel 1 exit /b 1
rc.exe /nologo /I"$sdkRoot\include" /fo"$buildRoot\plugin.res" plugin.rc
if errorlevel 1 exit /b 1
link.exe /nologo /DLL /INCREMENTAL:NO /Brepro /OPT:REF /OPT:ICF /MACHINE:X64 /OUT:"$buildRoot\d2rl-runeword-tooltip.dll" "$buildRoot\plugin.obj" "$buildRoot\plugin.res" user32.lib
if errorlevel 1 exit /b 1
cl.exe $common "$sourceRoot\tests\runtime_tests.cpp" /Fo"$buildRoot\runtime_tests.obj" /Fe"$buildRoot\runtime_tests.exe" /link user32.lib /INCREMENTAL:NO
if errorlevel 1 exit /b 1
"$buildRoot\runtime_tests.exe" $testArguments
exit /b %errorlevel%
"@
$batchPath=Join-Path $buildRoot 'build-release.cmd'
[IO.File]::WriteAllText($batchPath,$batch,[Text.UTF8Encoding]::new($false))
& cmd.exe /d /c $batchPath
if($LASTEXITCODE -ne 0){throw "Build/tests failed ($LASTEXITCODE)."}
$dll=Get-Item -LiteralPath (Join-Path $buildRoot 'd2rl-runeword-tooltip.dll')
if($dll.VersionInfo.FileVersion -ne '1.0.1' -or $dll.VersionInfo.ProductVersion -ne '1.0.1' -or $dll.VersionInfo.CompanyName -ne 'MadMike'){throw 'Metadata mismatch'}
$dll | Select-Object FullName,@{n='FileVersion';e={$_.VersionInfo.FileVersion}},@{n='ProductVersion';e={$_.VersionInfo.ProductVersion}}
Get-FileHash -LiteralPath $dll.FullName -Algorithm SHA256
