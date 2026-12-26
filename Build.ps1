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
$leaf = 'VHENG-' + [guid]::NewGuid().ToString('N') + '.exe'
$candidate = Join-Path $OutputDirectory $leaf
$copy = Join-Path $PSScriptRoot $leaf
try {
    & $Compiler @common @units @libs '-ld3d11' '-ldxgi' '-lz' '-lole32' '-lshell32' '-luuid' '-o' $candidate
    if ($LASTEXITCODE -or ![IO.File]::Exists($candidate)) { throw 'Format 50 application build failed.' }
    $digest = (Get-FileHash -LiteralPath $candidate -Algorithm SHA256).Hash
    foreach ($dll in 'avcodec-62.dll','avformat-62.dll','avutil-60.dll','swresample-6.dll') {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $dll) -Destination $OutputDirectory -Force
    }
    if ($CompileChecks -or $Install) {
        & (Join-Path $PSScriptRoot 'checks\format50_roundtrip.ps1') -Exe $candidate -Sensors:$Sensors
    }
    Publish-VhengExecutable $candidate $exe $digest
    if ($Install) {
        [IO.File]::Copy($exe, $copy)
        $installed = Join-Path $PSScriptRoot 'VHENG.exe'
        Publish-VhengExecutable $copy $installed $digest
        Write-Output "Installed user build $installed"
    }
    Write-Output "Built VHENG Format 50 (sensors $([bool]$Sensors)): $exe"
    Write-Output "SHA-256 $digest"
} finally {
    if ([IO.File]::Exists($candidate)) { [IO.File]::Delete($candidate) }
    if ($Install -and [IO.File]::Exists($copy)) { [IO.File]::Delete($copy) }
}
