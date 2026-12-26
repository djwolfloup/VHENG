# Run by format50_roundtrip.ps1 inside its own temporary directory.
param([Parameter(Mandatory=$true)][string]$Exe,
      [Parameter(Mandatory=$true)][string]$Directory, [switch]$Sensors)
$ErrorActionPreference = 'Stop'
function Invoke-Vheng422 {
    param([string[]]$Arguments, [switch]$Reject, [switch]$ExpectProgress)
    $proc = New-Object System.Diagnostics.Process
    try {
        $proc.StartInfo.FileName = $Exe
        $proc.StartInfo.Arguments = ($Arguments | ForEach-Object { '"' + $_ + '"' }) -join ' '
        $proc.StartInfo.UseShellExecute = $false
        $proc.StartInfo.CreateNoWindow = $true
        $proc.StartInfo.RedirectStandardError = $true
        $proc.StartInfo.RedirectStandardOutput = $true
        [void]$proc.Start()
        $messages = $proc.StandardError.ReadToEndAsync()
        $summary = $proc.StandardOutput.ReadToEnd()
        $proc.WaitForExit()
        $err = $messages.GetAwaiter().GetResult()
        if ($Reject) {
            if ($proc.ExitCode -ne 1 -or !$err -or (Test-Path -LiteralPath $Arguments[2])) {
                throw "Expected a clean rejection without partial output for $($Arguments[1])"
            }
            return
        }
        if ($proc.ExitCode -or !$summary) { throw "4:2:2 operation failed $err" }
        if (!$Sensors -and ($err -or $summary -match 'frames processed')) { throw "Unexpected release diagnostics $err" }
        if ($Sensors -and $ExpectProgress -and $err -notmatch '\[VHENG\] 48 frames processed') {
            throw 'Missing diagnostic progress in the sensor build'
        }
    } finally {
        $proc.Dispose()
    }
}
function Test-Vheng422RoundTrip([string]$Name,[string]$Format,[byte[]]$Data) {
    $source = Join-Path $Directory "$Name.yuv"
    $archive = Join-Path $Directory "$Name.vheng"
    $restored = Join-Path $Directory "$Name-restored.yuv"
    [IO.File]::WriteAllBytes($source,$Data)
    Invoke-Vheng422 -Arguments @('--compress',$source,$archive,'33x19',$Format,'30') -ExpectProgress
    Invoke-Vheng422 -Arguments @('--decompress',$archive,$restored) -ExpectProgress
    if ((Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $restored).Hash) {
        throw "4:2:2 samples changed in $Name"
    }
    return ,([IO.File]::ReadAllBytes($archive))
}

# Independent frame size and independent Cb/Cr patterns on full-height odd edges.
$stride = 33*19 + 2*17*19
$eight = New-Object byte[] (97*$stride)
$words = New-Object byte[] (2*$eight.Length)
$rng = New-Object Random 728
$first = New-Object byte[] $stride
$rng.NextBytes($first)
for ($i=0; $i -lt 97; ++$i) {
    $off = $i*$stride
    [Array]::Copy($first,0,$eight,$off,$stride)
    $eight[$off+33*19-1] = $i
    $eight[$off+33*19+17*19-1] = 255-$i
    $eight[$off+$stride-1] = $i+100
    for ($j=$off; $j -lt $off+$stride; ++$j) {
        $v = [int]$eight[$j] * 4
        $words[2*$j] = $v -band 255
        $words[2*$j+1] = $v -shr 8
    }
}
$a = Test-Vheng422RoundTrip 'byte-422' 'yuv422p' $eight
$b = Test-Vheng422RoundTrip 'shift-422' 'yuv422p10le' $words
if ([Text.Encoding]::ASCII.GetString($a,0,5) -ne 'A108X' -or [Text.Encoding]::ASCII.GetString($b,0,5) -ne 'A110X') {
    throw 'Incorrect 4:2:2 signature'
}
# The storage byte is the only body difference for a group of exact multiples of four.
$at = 31 + $a[14]
$bt = 31 + $b[14]
foreach ($group in 0,1,2) {
    $length = [int][BitConverter]::ToUInt64($a,$at)
    if ([BitConverter]::ToUInt64($b,$bt) -ne ($length+1) -or $b[$bt+8] -ne 2 -or
        [Convert]::ToBase64String($a,$at+8,$length) -cne [Convert]::ToBase64String($b,$bt+9,$length)) {
        throw "Shifted and byte packets disagree in group $group"
    }
    $at += 8+$length
    $bt += 9+$length
}
if ($at -ne $a.Length -or $bt -ne $b.Length) { throw 'Wrong 4:2:2 group bounds' }

# Padding at the end of Cr affects only group two. A low bit forces native words in the tail.
$words[96*$stride*2-1] = 255
$words[-2] = 255
$words[-1] = 3
$b = Test-Vheng422RoundTrip 'mixed-422' 'yuv422p10le' $words
$bt = 31+$b[14]
foreach ($mode in 2,1,0) {
    if (($b[$bt+8] -band 3) -ne $mode) { throw "Incorrect 4:2:2 storage flag, expected $mode" }
    $bt += 8 + [BitConverter]::ToUInt64($b,$bt)
}
if ($bt -ne $b.Length) { throw 'Incorrect 4:2:2 mixed group extent' }

# Packed rows store 17 pairs at width 33. Exercise complete blocks, a final
# pair, reversed chroma order and nonzero alignment bits in big-endian words.
foreach ($case in @(@('yvyu422',2),@('y210be',4))) {
    $packed = New-Object byte[] (97 * 34 * 19 * $case[1])
    (New-Object Random 422).NextBytes($packed)
    [void](Test-Vheng422RoundTrip $case[0] $case[0] $packed)
}

# The 33-pixel luma plane has an interior tile, a one-column tail and a three-row
# bottom edge. Pin the compact video zero model archives.
foreach ($case in @(
    @('byte-422.vheng', '827217BBC697F491D3ADD261BC78DB06C2DCA2AD49C9CCA0598F021C98A2A015'),
    @('mixed-422.vheng', '30ED974F3CFDE6308E463F3F9911320045932799140BDFF90DC8DC3FD037A232'),
    @('yvyu422.vheng', '9B040105B42DDD7300D3E08ABB9B4FC9BF3614AC86794BFFB04AE26C369977DA'),
    @('y210be.vheng', '96BB4066E59F73DED58A721FD4F3979039D97D84A1EC06CA792DA455C30C2D4A')
)) {
    $file = Join-Path $Directory $case[0]
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $case[1]) {
        throw "The 4:2:2 archive changed for $($case[0])"
    }
}

# This 2x2 file uses the retired byte-row encoding for 10-bit 4:2:2.
# Its body is valid under the old layout. The current reader must reject it.
$legacy = Join-Path $Directory 'old-422.vheng'
$out = Join-Path $Directory 'old-422.yuv'
[IO.File]::WriteAllBytes($legacy,[Convert]::FromBase64String('UUIwMTYyAgAAAAIAAAALeXV2NDIycDEwbGUBAAAAHgAAAAEAAAAAAAAAbAAAAAAAAAAAAIABAAAAAAAAAAABAAAAAAAAAAAAAAACAAAAAgAAAAIAAAAAAAAAAAAAAAEAAAAAAAAABgAgIj1vAA0A/////v1O7rB9u5UABQDkWhyqCwD8bcBby/nObLnmBQDyLQ5UAPq6ZRk4FZAjNXA='))
Invoke-Vheng422 -Arguments @('--decompress',$legacy,$out) -Reject
$reject = Join-Path $Directory 'reject-422.vheng'
$bad = Join-Path $Directory 'reject-422.yuv'
[IO.File]::WriteAllBytes($bad,(New-Object byte[] (2*$stride)))
foreach ($fmt in 'missing_format','vaapi') {
    Invoke-Vheng422 -Arguments @('--compress',$bad,$reject,'33x19',$fmt,'30') -Reject
}
[IO.File]::WriteAllBytes($bad,(New-Object byte[] ($stride-1)))
foreach ($fmt in 'yuv422p','yuv422p10le') {
    Invoke-Vheng422 -Arguments @('--compress',$bad,$reject,'33x19',$fmt,'30') -Reject
}
if (Test-Path -LiteralPath $reject) { throw 'Unexpected output on rejection' }
