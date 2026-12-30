param(
    [string]$Compiler = 'C:\msys64\ucrt64\bin\g++.exe',
    [string]$FfmpegSdk = (Join-Path $PSScriptRoot 'vendor\ffmpeg'),
    [switch]$CompileChecks,
    [switch]$Install,
    [string]$OutputDirectory,
    [switch]$Sensors
)
$ErrorActionPreference = 'Stop'
if ($Install -and $Sensors) { throw 'Sensor builds are for development only. Omit -Sensors to install.' }
$env:PATH = (Split-Path -Parent $Compiler) + ';' + $env:PATH
if (!$OutputDirectory) {
    $folder = if ($Sensors) { 'build\sensors' } else { 'build\review' }
    $OutputDirectory = Join-Path $PSScriptRoot $folder
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$exe = Join-Path $OutputDirectory 'VHENG.exe'
if ([IO.Path]::GetFullPath($exe) -eq [IO.Path]::GetFullPath((Join-Path $PSScriptRoot 'VHENG.exe'))) {
    throw 'Use a build directory and -Install to replace the installed application.'
}
$other = if ($Sensors) { 'build\review' } else { 'build\sensors' }
if ($exe -eq (Join-Path $PSScriptRoot "$other\VHENG.exe")) {
    throw 'The output directory is reserved for the other build mode.'
}
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$common = @('-std=c++20','-O3','-Wall','-Wextra','-Wpedantic','-Werror','-static','-municode',
    '-DNOMINMAX','-I',$PSScriptRoot,'-I',(Join-Path $FfmpegSdk 'include'))
# One switch controls application diagnostics, library assertions and debug symbols.
if ($Sensors) { $common += @('-DVHENG_SENSORS=1','-UNDEBUG','-g1') }
else { $common += @('-DVHENG_SENSORS=0','-DNDEBUG','-s','-Wl,--no-insert-timestamp') }
$units = @('VHENG_Spatial.cpp','reader/VHENG_Spatial.cpp','VHENG_UI.cpp') |
    ForEach-Object { Join-Path $PSScriptRoot $_ }
$libs = @('libavformat.dll.a','libavcodec.dll.a','libavutil.dll.a') |
    ForEach-Object { Join-Path (Join-Path $FfmpegSdk 'lib') $_ }
# Build a new file every time. A failed compiler or test leaves the previous
# executable in place. Publish on the same volume only after checking the file.
function Publish-VhengExecutable([string]$Source, [string]$Target, [string]$Digest) {
    if ((Get-FileHash -LiteralPath $Source -Algorithm SHA256).Hash -ne $Digest) {
        throw 'The executable changed after compilation.'
    }
    if ([IO.File]::Exists($Target)) {
        # PowerShell 5.1 converts ordinary $null to an empty backup path.
        [IO.File]::Replace($Source, $Target, [System.Management.Automation.Language.NullString]::Value)
    } else {
        [IO.File]::Move($Source, $Target)
    }
    if ((Get-FileHash -LiteralPath $Target -Algorithm SHA256).Hash -ne $Digest) {
        throw "Published executable does not match the build at $Target"
    }
}
$binary = Join-Path $PSScriptRoot 'tables/universal.bin'
if ((Get-FileHash $binary).Hash -ne 'C456845ABBD2D41BA213A37587773AF2378E16A66D8CC1CDCD7D1C6DBAD9B177') { throw 'Wrong magnitude table revision' }
$object = Join-Path $OutputDirectory 'universal.o'
Push-Location (Split-Path -Parent $binary)
try {
    & (Join-Path (Split-Path -Parent $Compiler) 'objcopy.exe') -I binary -O pe-x86-64 -B i386:x86-64 --rename-section '.data=.rdata,alloc,load,readonly,data,contents' universal.bin $object
    if ($LASTEXITCODE) { throw 'Embedding magnitude table failed' }
} finally { Pop-Location }
$units += $object
if ((Get-FileHash (Join-Path $PSScriptRoot 'tables/wider.bin')).Hash -ne 'B895BE2840AB5EF3921746ECAA8050963FC3EA63727150A45E6035272E626A93') {throw 'Wider library mismatch'}
$wide=Join-Path $OutputDirectory 'wider.o'
Push-Location (Split-Path -Parent $binary)
try {
    & (Join-Path (Split-Path -Parent $Compiler) 'objcopy.exe') -I binary -O pe-x86-64 -B i386:x86-64 --rename-section '.data=.rdata,alloc,load,readonly,data,contents' wider.bin $wide
    if ($LASTEXITCODE) {throw 'Embedding wider library failed'}
} finally {Pop-Location}
$units += $wide
$leaf = 'VHENG-' + [guid]::NewGuid().ToString('N') + '.exe'
$candidate = Join-Path $OutputDirectory $leaf
$copy = Join-Path $PSScriptRoot $leaf
try {
    & $Compiler @common @units @libs '-ld3d11' '-ldxgi' '-lz' '-lole32' '-lshell32' '-luuid' '-o' $candidate
    if ($LASTEXITCODE -or ![IO.File]::Exists($candidate)) { throw 'Format 80 application build failed.' }
    $digest = (Get-FileHash -LiteralPath $candidate -Algorithm SHA256).Hash
    foreach ($dll in 'avcodec-62.dll','avformat-62.dll','avutil-60.dll','swresample-6.dll') {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $dll) -Destination $OutputDirectory -Force
    }
    if ($CompileChecks -or $Install) {
        & (Join-Path $PSScriptRoot 'checks\format80_roundtrip.ps1') -Exe $candidate -Sensors:$Sensors
    }
    Publish-VhengExecutable $candidate $exe $digest
    if ($Install) {
        [IO.File]::Copy($exe, $copy)
        $installed = Join-Path $PSScriptRoot 'VHENG.exe'
        Publish-VhengExecutable $copy $installed $digest
        Write-Output "Installed user build $installed"
    }
    Write-Output "Built VHENG Format 80 RC8 (sensors $([bool]$Sensors)): $exe"
    Write-Output "SHA-256 $digest"
} finally {
    if ([IO.File]::Exists($candidate)) { [IO.File]::Delete($candidate) }
    if ($Install -and [IO.File]::Exists($copy)) { [IO.File]::Delete($copy) }
}
