param(
    [string]$Compiler = 'C:\msys64\ucrt64\bin\g++.exe',
    [string]$FfmpegSdk = (Join-Path $PSScriptRoot 'vendor\ffmpeg'),
    [switch]$CompileChecks,
    [switch]$Install,
    [string]$OutputDirectory = (Join-Path $PSScriptRoot 'build\review')
)
$ErrorActionPreference = 'Stop'
$env:PATH = (Split-Path -Parent $Compiler) + ';' + $env:PATH
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$exe = Join-Path $OutputDirectory 'VHENG.exe'
if ([IO.Path]::GetFullPath($exe) -eq [IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'VHENG.exe'))) {
    throw 'Use a build directory and -Install to replace the installed application.'
}
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$common = @('-std=c++20','-O3','-Wall','-Wextra','-Wpedantic','-Werror','-static','-municode',
    '-DNOMINMAX','-I',$PSScriptRoot,'-I',(Join-Path $FfmpegSdk 'include'))
$units = @('VHENG_Spatial.cpp','VHENG_UI.cpp') |
    ForEach-Object { Join-Path $PSScriptRoot $_ }
$libs = @('libavformat.dll.a','libavcodec.dll.a','libavutil.dll.a') |
    ForEach-Object { Join-Path (Join-Path $FfmpegSdk 'lib') $_ }
& $Compiler @common @units @libs '-lz' '-lole32' '-lshell32' '-luuid' '-o' $exe
if($LASTEXITCODE){throw 'Format 50 application build failed.'}
foreach ($dll in 'avcodec-62.dll','avformat-62.dll','avutil-60.dll','swresample-6.dll') {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $dll) -Destination $OutputDirectory -Force
}
if($CompileChecks){ & (Join-Path $PSScriptRoot 'checks\format50_roundtrip.ps1') -Exe $exe }
if($Install){Copy-Item -LiteralPath $exe -Destination (Join-Path $PSScriptRoot 'VHENG.exe') -Force}
Write-Output "Built VHENG Format 50 RC4: $exe"
