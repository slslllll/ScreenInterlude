param([string]$CompilerBin = '', [switch]$Diagnostics, [string]$OutputPath = '')
$ErrorActionPreference = 'Stop'
$cpp = if ($CompilerBin) { Join-Path $CompilerBin 'g++.exe' } else { 'g++.exe' }
$rc = if ($CompilerBin) { Join-Path $CompilerBin 'windres.exe' } else { 'windres.exe' }
$buildDir = Join-Path $PSScriptRoot '.build'
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
$object = Join-Path $buildDir 'app.o'
$fileName = if ($Diagnostics) { 'ScreenInterlude-diagnostics.exe' } else { 'ScreenInterlude.exe' }
$output = if ($OutputPath) { $OutputPath } else { Join-Path (Split-Path $PSScriptRoot) $fileName }
$defines = @(if ($Diagnostics) { '-DEYEREST_DIAGNOSTICS' })
& $rc --codepage=65001 -I $PSScriptRoot -i (Join-Path $PSScriptRoot 'app.rc') -o $object
if ($LASTEXITCODE -ne 0) { throw 'Resource compilation failed' }
& $cpp (Join-Path $PSScriptRoot 'main.cpp') $object @defines -std=c++17 -Os -ffunction-sections -fdata-sections -s -municode -mwindows -static -fno-exceptions -fno-rtti -luser32 -lgdi32 -lshell32 -lwtsapi32 -lole32 -luuid -lcomctl32 -lshcore -lversion -lwinhttp -lbcrypt '-Wl,--gc-sections' -o $output
if ($LASTEXITCODE -ne 0) { throw 'C++ compilation failed' }
Write-Output $output

