param([Parameter(Mandatory=$true)][string]$Exe, [switch]$Sensors)
$ErrorActionPreference = 'Stop'
# Check the executable built by this invocation. A quiet log alone does not
# establish that diagnostic branches were removed before compilation.
function Get-ReferenceDigest([string]$Path) {
    # Compare every payload byte to the frozen reference and check the new version separately.
    $data = [IO.File]::ReadAllBytes($Path)
    if ($data[5] -ne 80) { throw 'Incorrect archive version' }
    $data[5] = 70
    $hash = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($hash.ComputeHash($data)).Replace('-','') }
    finally { $hash.Dispose() }
}
function Test-VhengBuildMode {
    $image = [IO.File]::ReadAllBytes($Exe)
    $binary = [Text.Encoding]::ASCII.GetString($image)
    if (!$Sensors) {
        # MinGW -s strips the COFF symbol table, including long debug section names.
        $pe = [BitConverter]::ToInt32($image,60)
        if ([BitConverter]::ToUInt32($image,$pe) -ne 0x4550 -or
            [BitConverter]::ToUInt32($image,$pe+12) -ne 0 -or
            [BitConverter]::ToUInt32($image,$pe+16) -ne 0) {
            throw 'Expected a stripped Windows user executable.'
        }
        foreach ($marker in @('[VHENG] ', ' frames processed', 'Tile map size mismatch',
                'Residual outside native range', 'Internal value packet role out of range',
                'Group index position mismatch', 'Decoded group length mismatch', 'Missing preceding luma plane')) {
            if ($binary.Contains($marker)) { throw "Developer diagnostic in normal executable ($marker)" }
        }
    } elseif (!$binary.Contains('[VHENG] ')) {
        throw 'Missing developer progress in sensor executable'
    }
}
Test-VhengBuildMode
$available = & $Exe --formats
if ($LASTEXITCODE -or $available -notcontains 'rgb24 QB016' -or
    $available -notcontains 'p010le QQ016' -or $available -notcontains 'yuv422p12le QW016' -or
    $available -notcontains 'gray16be QD016' -or $available -notcontains 'grayf32le QS016') {
    throw 'Missing software format or unexpected dispatch'
}
function Test-GroupReport([string]$Path, [int]$Frames, [long]$NativeBytes, [string[]]$Lines) {
    # Read group boundaries from the archive independently of the console presentation.
    $data = [IO.File]::ReadAllBytes($Path)
    $offset = 31 + $data[14]
    if ([BitConverter]::ToUInt64($data,$offset-8) -ne $Frames) { throw 'Wrong stored frame count' }
    $groups = 0
    while ($offset -lt $data.Length) {
        $length = [BitConverter]::ToUInt64($data,$offset)
        $offset += 8
        if (!$length -or $length -gt ($data.Length-$offset)) { throw 'Invalid group size' }
        $offset += [int]$length
        ++$groups
    }
    if ($groups -ne [Math]::Ceiling($Frames/48.0)) { throw "Incorrect group count for $Frames frames" }
    $culture = [Globalization.CultureInfo]::InvariantCulture
    $size = $data.Length.ToString('N0',$culture)
    $ratio = ($NativeBytes / [double]$data.Length).ToString('F2',$culture)
    $unit = if ($Frames -eq 1) { 'frame' } else { 'frames' }
    $suffix = [regex]::Escape(" s | $size B | $ratio" + ":1 | $Frames $unit")
    if ($Lines.Count -ne 1 -or $Lines[0] -notmatch "^[^|]+ \| \d+\.\d{3}$suffix$") {
        throw "Unexpected completion line for $Frames frames ($Lines)"
    }
}
$dir = Join-Path ([IO.Path]::GetTempPath()) ('vheng80-' + [guid]::NewGuid())
[IO.Directory]::CreateDirectory($dir) | Out-Null
try {
    # Independent 17x19 sample counts. 4:2:2 has 9 columns and all 19 chroma rows.
    foreach ($case in @(
        @('yuv420p', (323+2*9*10)), @('yuv422p', (323+2*9*19)), @('yuv444p', (323*3)),
        @('yuv420p10le', (2*(323+2*9*10))), @('yuv422p10le', (2*(323+2*9*19))),
        @('yuv444p10le', (2*323*3)), @('gray16le', (2*323)), @('gray', 323),
        @('rgb24',969), @('bgra',1292), @('nv12',503), @('yuyv422',684), @('yuva420p',826),
        # Full vector blocks plus a one-sample tail for each extraction shape.
        @('bayer_bggr16be',646), @('nv42',969), @('p410be',1938), @('xyz12be',1938), @('0rgb',1292),
        @('gbrap10le',2584), @('yuv422p10be',1330), @('p010le',1006), @('yuv422p12le',1330),
        @('gray16be',646), @('gbrp16le',1938), @('rgba64be',2584), @('grayf32le',1292),
        @('pal8',1347), @('monow',57)
    )) {
        $format = $case[0]
        $size = [int]$case[1]
        $samples = New-Object byte[] ($size * 15)
        $rng = New-Object Random 81
        $frame = New-Object byte[] $size
        $rng.NextBytes($frame)
        for ($i=0; $i -lt 15; $i++) {
            $frame[$i] = $i
            [Array]::Copy($frame,0,$samples,$i*$size,$size)
        }
        $src = Join-Path $dir "$format.yuv"
        $encoded = Join-Path $dir "$format.vheng"
        $decoded = Join-Path $dir "$format-restored.yuv"
        [IO.File]::WriteAllBytes($src,$samples)
        & $Exe --compress $src $encoded 17x19 $format 30000/1001
        if ($LASTEXITCODE) { throw "Encoding failed for $format" }
        $archive = [IO.File]::ReadAllBytes($encoded)
        $magic = [Text.Encoding]::ASCII.GetString($archive,0,5)
        $expectedMagic = switch -Regex ($format) {
            '^gray16' { 'QD016'; break }
            '10(le|be)$' { 'QQ016'; break }
            '^p410be$' { 'QQ016'; break }
            '^(gbrp16le|rgba64be|yuv422p12le|bayer_bggr16be|xyz12be)$' { 'QW016'; break }
            '^(grayf32le|pal8|monow)$' { 'QS016'; break }
            default { 'QB016' }
        }
        $planes = switch -Regex ($format) {
            '^(gray|monow|bayer)' { 1; break }
            '^pal8$' { 2; break }
            '^(bgra|yuva|gbrap|rgba64|0rgb)' { 4; break }
            default { 3 }
        }
        $ten = $expectedMagic -eq 'QQ016'
        $roles = if ($ten) { 3*$planes } else { 2*$planes }
        $widthBytes = [int][Math]::Ceiling($roles/4.0)+[int]$ten
        if ($expectedMagic -in @("QB016","QS016")) { $widthBytes += 8720 }
        if ($expectedMagic -in @('QQ016','QW016')) {
            $widthBytes += 8721 + 3*[int]$archive[39+$archive[14]+$widthBytes+8720]
        }
        if ($archive[40+$archive[14]+$widthBytes] -ne 1) { throw "Expected regular group metadata for $format" }
        if ($expectedMagic -eq 'QQ016') { $expectedMagic = 'T1166' }
        if ($expectedMagic -in @('QB016','QS016')) { $expectedMagic = 'V1166' }
        if ($expectedMagic -eq 'QD016') { $expectedMagic='D1C17' }
        if ($expectedMagic -eq 'QW016') { $expectedMagic='W1P08' }
        if ($magic -ne $expectedMagic) { throw "Unexpected group dispatch for $format" }
        $info = & $Exe --info $encoded
        if ($LASTEXITCODE -or $info -ne "$magic | 17x19 | $format | 15 frames | $size B/frame | time base 1001/30000") {
            throw "Incorrect native layout report for $format"
        }
        & $Exe --decompress $encoded $decoded
        if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) { throw "Round trip failed for $format" }
    }
    foreach ($frames in 47,48,49,97) {
        $src = Join-Path $dir "$frames.yuv"
        $encoded = Join-Path $dir "$frames.vheng"
        $decoded = Join-Path $dir "$frames-restored.yuv"
        $samples = New-Object byte[] (384 * $frames)
        $rng = New-Object Random 53
        $rng.NextBytes($samples)
        [IO.File]::WriteAllBytes($src,$samples)
        $log = & $Exe --compress $src $encoded 16x16 yuv420p 30
        if ($LASTEXITCODE) { throw "Group boundary encode failed on $frames frames" }
        Test-GroupReport $encoded $frames $samples.Length $log
        & $Exe --decompress $encoded $decoded
        if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) {
            throw "Group boundary round trip failed for $frames frames"
        }
        if ((Get-Item -LiteralPath $decoded).Attributes -band [IO.FileAttributes]::SparseFile) {
            throw "Sparse attribute remained on decoded output for $frames frames"
        }
    }
    foreach ($frames in 1, 48, 49, 97) {
        $src = Join-Path $dir "fixed-$frames.yuv"
        $encoded = Join-Path $dir "fixed-$frames.vheng"
        $decoded = Join-Path $dir "fixed-$frames-restored.yuv"
        [IO.File]::WriteAllBytes($src, (New-Object byte[] (96*80*3/2*$frames)))
        $log = & $Exe --compress $src $encoded 96x80 yuv420p 30
        if ($LASTEXITCODE) { throw "Fixed group encode failed on $frames frames" }
        Test-GroupReport $encoded $frames (96*80*3/2*$frames) $log
        & $Exe --decompress $encoded $decoded
        if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) {
            throw "Fixed terminal group failed on $frames frames"
        }
        if ((Get-Item -LiteralPath $decoded).Attributes -band [IO.FileAttributes]::SparseFile) {
            throw "Sparse attribute remained on zero-filled output for $frames frames"
        }
    }
    # Cross the original 512-level threshold within one archive and end on a one-level group.
    $src = Join-Path $dir 'palette-boundary.yuv'
    $encoded = Join-Path $dir 'palette-boundary.vheng'
    $decoded = Join-Path $dir 'palette-boundary-restored.yuv'
    $samples = New-Object byte[] (97 * 33 * 17 * 2)
    for ($i=0; $i -lt 97; ++$i) {
        $levels = if ($i -lt 48) { 512 } elseif ($i -lt 96) { 513 } else { 1 }
        for ($j=0; $j -lt 561; ++$j) {
            $word = if ($levels -eq 1) { 65535 } else { ($j % $levels) * 97 }
            $pos = 2*($i*561+$j)
            $samples[$pos] = $word -band 255
            $samples[$pos+1] = $word -shr 8
        }
    }
    [IO.File]::WriteAllBytes($src,$samples)
    & $Exe --compress $src $encoded 33x17 gray16le 30
    if ($LASTEXITCODE) { throw 'Mixed palette group encoding failed' }
    & $Exe --decompress $encoded $decoded
    if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) {
        throw 'Mixed palette group reconstruction failed'
    }
    # Four grayscale packet pairs occupy two selector bytes after the group length.
    $scanHeader = 8 + 2
    # Consecutive ranks are no cheaper than the native residuals, even below 1,024.
    foreach ($k in 512,1024,1025,2048,2049,4096,4097) {
        foreach ($spread in $false,$true) {
            $label = "levels-$k-$spread"
            $src = Join-Path $dir "$label.yuv"
            $encoded = Join-Path $dir "$label.vheng"
            $decoded = Join-Path $dir "$label-restored.yuv"
            $samples = New-Object byte[] (128*96*2)
            $step = if ($spread) { [int][Math]::Floor(65535/($k-1)) } else { 1 }
            for ($i=0;$i -lt 128*96;++$i) {
                $v = (($i % $k) * $step)
                $samples[2*$i] = $v -band 255
                $samples[2*$i+1] = $v -shr 8
            }
            [IO.File]::WriteAllBytes($src,$samples)
            & $Exe --compress $src $encoded 128x96 gray16le 30
            if ($LASTEXITCODE) { throw "Ladder encode failed for $label" }
            $bytes = [IO.File]::ReadAllBytes($encoded)
            $expected = if ($spread -and $k -le 4096) { 192 } else { 128 }
            if ($bytes[31+$bytes[14]+$scanHeader] -ne $expected) { throw "Unexpected group choice for $label" }
            & $Exe --decompress $encoded $decoded
            if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) {
                throw "Ladder reconstruction failed for $label"
            }
        }
    }
    # These 256 sparse levels now repeat in rank space. Check all four independent stationary packet pairs.
    $src = Join-Path $dir 'repeat.yuv'
    $encoded = Join-Path $dir 'repeat.vheng'
    $decoded = Join-Path $dir 'repeat-out.yuv'
    $samples = New-Object byte[] (64*64*2*48)
    $rng = New-Object Random 54
    for ($j=0; $j -lt 4096; ++$j) { $samples[2*$j+1] = $rng.Next(256) }
    for ($i=1; $i -lt 48; ++$i) { [Array]::Copy($samples,0,$samples,$i*8192,8192) }
    [IO.File]::WriteAllBytes($src,$samples)
    & $Exe --compress $src $encoded 64x64 gray16le 30
    if ($LASTEXITCODE) { throw 'Repeated frame encode failed' }
    $bytes = [IO.File]::ReadAllBytes($encoded)
    if ($bytes[31+$bytes[14]+$scanHeader] -ne 193) { throw 'Stationary rank group changed' }
    $regionalDigests = [ordered]@{repeat = (Get-ReferenceDigest $encoded)}
    & $Exe --decompress $encoded $decoded
    if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) { throw 'Repeated frames changed' }
    # The index must reject a declared group extending beyond EOF before publication.
    $bad = Join-Path $dir 'bad-length.vheng'
    $restored = Join-Path $dir 'bad-length.yuv'
    $bytes = [IO.File]::ReadAllBytes($encoded)
    $lengthOffset = 31 + $bytes[14]
    [Array]::Copy([BitConverter]::GetBytes([UInt64]::MaxValue),0,$bytes,$lengthOffset,8)
    [IO.File]::WriteAllBytes($bad,$bytes)
    function Test-ArchiveRejection([string]$Reason) {
        # PowerShell 5 converts redirected native stderr into an error record.
        # Only the expected rejection runs under Continue. Check exit status and publication.
        $ErrorActionPreference = 'Continue'
        & $Exe --decompress $bad $restored 2>$null
        if ($LASTEXITCODE -ne 1 -or (Test-Path -LiteralPath $restored)) {
            throw "Expected a clean rejection for $Reason (exit $LASTEXITCODE)"
        }
    }
    Test-ArchiveRejection 'oversized group'
    # The signature must match the current native layout for every plane.
    foreach ($case in @(
        @('yuv444p10le','QB016'), @('yuv420p','QQ016'), @('gray16le','QB016'), @('gray','QD016')
    )) {
        $broken = [IO.File]::ReadAllBytes((Join-Path $dir ($case[0]+'.vheng')))
        [Text.Encoding]::ASCII.GetBytes($case[1]).CopyTo($broken,0)
        [IO.File]::WriteAllBytes($bad,$broken)
        Test-ArchiveRejection "signature mismatch for $($case[0])"
    }
    # An inferred, single-level rank plane still has two terminated packets.
    $broken = [IO.File]::ReadAllBytes((Join-Path $dir 'palette-boundary.vheng'))
    $broken[-1] = 1
    [IO.File]::WriteAllBytes($bad,$broken)
    Test-ArchiveRejection 'single-level palette range termination'
    # Two grayscale selector bytes follow the group length. Check the next byte
    # before any output is published, including invalid uses of command 193.
    foreach ($case in @(
        @('repeat.vheng', 194, 'unknown palette prediction'),
        @('levels-512-True.vheng', 193, 'single-frame stationary palette')
    )) {
        $broken = [IO.File]::ReadAllBytes((Join-Path $dir $case[0]))
        $broken[31+$broken[14]+$scanHeader] = [byte]$case[1]
        [IO.File]::WriteAllBytes($bad,$broken)
        Test-ArchiveRejection $case[2]
    }
    # A repeated group can use its preceding ranks. The following constant
    # group starts afresh, followed by one spatial frame with its own levels.
    $mixed = New-Object byte[] (97*8192)
    [Array]::Copy($samples,0,$mixed,0,$samples.Length)
    [Array]::Copy($samples,0,$mixed,96*8192,8192)
    $mixedSource = Join-Path $dir 'mixed-ranks.yuv'
    $mixedPacket = Join-Path $dir 'mixed-ranks.vheng'
    $mixedRestored = Join-Path $dir 'mixed-ranks-out.yuv'
    [IO.File]::WriteAllBytes($mixedSource,$mixed)
    & $Exe --compress $mixedSource $mixedPacket 64x64 gray16le 30
    if ($LASTEXITCODE) { throw 'Mixed rank encoding failed' }
    $groups = [IO.File]::ReadAllBytes($mixedPacket)
    $first = 31 + $groups[14]
    $second = $first + 8 + [BitConverter]::ToUInt64($groups,$first)
    $third = $second + 8 + [BitConverter]::ToUInt64($groups,$second)
    if ($groups[$first+$scanHeader] -ne 193 -or $groups[$second+$scanHeader] -ne 192 -or $groups[$third+$scanHeader] -ne 192) {
        throw 'Unexpected mixed rank group commands'
    }
    & $Exe --decompress $mixedPacket $mixedRestored
    if ($LASTEXITCODE -or (Get-FileHash $mixedSource).Hash -ne (Get-FileHash $mixedRestored).Hash) {
        throw 'Mixed rank references were not reset at group boundaries'
    }
    $groups[$second+$scanHeader] = 193
    [IO.File]::WriteAllBytes($bad,$groups)
    Test-ArchiveRejection 'single-level stationary palette'
    $emptyError = [IO.File]::ReadAllBytes((Join-Path $dir 'fixed-1.vheng'))
    $invalid = $emptyError.Clone()
    $invalid[5] = 70
    [IO.File]::WriteAllBytes($bad,$invalid)
    Test-ArchiveRejection 'previous archive revision'

    # A flat frame ends in a 68-byte striped sign stream and eight terminal rANS states.
    $headerAt = 31+$emptyError[14]+8+3
    foreach ($pos in $headerAt,($headerAt+1),($headerAt+8719)) {
        $invalid = $emptyError.Clone()
        $invalid[$pos] = $invalid[$pos] -bor 128
        [IO.File]::WriteAllBytes($bad,$invalid)
        Test-ArchiveRejection 'Invalid magnitude selector or map padding'
    }
    $invalid = $emptyError.Clone()
    $invalid[-136] = 255
    [IO.File]::WriteAllBytes($bad,$invalid)
    Test-ArchiveRejection 'Invalid magnitude sign length' 
    foreach ($index in 65,69,104,1,8) {
        if ($emptyError[-$index] -ne 0) { throw 'Unexpected empty range packet' }
        $emptyError[-$index] = 1
        [IO.File]::WriteAllBytes($bad,$emptyError)
        Test-ArchiveRejection 'range endpoint or prefix'
        $emptyError[-$index] = 0
    }
    # Keep the outer group length valid and remove one byte from its final range packet.
    $cut = New-Object byte[] ($emptyError.Length-1)
    [Array]::Copy($emptyError,$cut,$cut.Length)
    $at = 31 + $cut[14]
    [BitConverter]::GetBytes([uint64]($cut.Length-$at-8)).CopyTo($cut,$at)
    [IO.File]::WriteAllBytes($bad,$cut)
    Test-ArchiveRejection 'short final range packet'
    $emptyError[0] = 0
    [IO.File]::WriteAllBytes($bad,$emptyError)
    Test-ArchiveRejection 'unknown stream signature'
    # One high bit in the final Cr sample of group 2 forces literal padding for that group only.
    $src = Join-Path $dir 'mixed-padding.yuv'
    $encoded = Join-Path $dir 'mixed-padding.vheng'
    $decoded = Join-Path $dir 'mixed-padding-restored.yuv'
    $frameBytes = 16 * 16 * 3
    $samples = New-Object byte[] ($frameBytes * 97)
    $samples[96*$frameBytes-1] = 128
    [IO.File]::WriteAllBytes($src,$samples)
    & $Exe --compress $src $encoded 16x16 yuv420p10le 30
    if ($LASTEXITCODE) { throw 'Mixed padding encode failed' }
    $archive = [IO.File]::ReadAllBytes($encoded)
    $offset = 31 + $archive[14]
    foreach ($mode in 2,1,2) {
        if ($archive[$offset+8] -ne $mode) { throw 'Incorrect group padding mode' }
        $offset += 8 + [BitConverter]::ToUInt64($archive,$offset)
    }
    if ($offset -ne $archive.Length) { throw 'Incorrect final group extent' }
    & $Exe --decompress $encoded $decoded
    if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) {
        throw 'Mixed padding reconstruction failed'
    }
    $first = 31 + $archive[14] + 8
    foreach ($invalid in 3,6,7,128) {
        $archive[$first] = $invalid
        [IO.File]::WriteAllBytes($bad,$archive)
        Test-ArchiveRejection 'invalid ten-bit group flags'
    }
    $archive[$first] = 2
    # Reject the earlier, incompatible ten-bit prediction syntax.
    [Text.Encoding]::ASCII.GetBytes('MP100').CopyTo($archive,0)
    [IO.File]::WriteAllBytes($bad,$archive)
    Test-ArchiveRejection 'obsolete ten-bit stream'
    # One low bit in the last word vetoes the byte shortcut. Exercise 10-bit extremes.
    $samples[96*$frameBytes-1] = 0
    $samples[-2] = 255
    $samples[-1] = 3
    $src = Join-Path $dir 'low-bit.yuv'
    $encoded = Join-Path $dir 'low-bit.vheng'
    $decoded = Join-Path $dir 'low-bit-restored.yuv'
    [IO.File]::WriteAllBytes($src,$samples)
    & $Exe --compress $src $encoded 16x16 yuv420p10le 30
    if ($LASTEXITCODE) { throw 'Low-bit encode failed' }
    $archive = [IO.File]::ReadAllBytes($encoded)
    $offset = 31 + $archive[14]
    foreach ($mode in 2,2,0) {
        if (($archive[$offset+8] -band 3) -ne $mode) { throw 'Incorrect shifted-byte eligibility' }
        $offset += 8 + [BitConverter]::ToUInt64($archive,$offset)
    }
    & $Exe --decompress $encoded $decoded
    if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) {
        throw 'Low-bit reconstruction failed'
    }
    # CPU reference digests pin the selected modes and both color maps.
    # The five files use three 96x96 frames. Only luma moves in the pan cases.
    $cases = @(@(8,0), @(8,2), @(10,0), @(10,2), @(16,0))
    foreach ($test in $cases) {
        $bits, $shift = $test
        $label = "previous-$bits-$shift"
        $format = switch ($bits) { 8 { 'yuv420p' } 10 { 'yuv420p10le' } 16 { 'gray16le' } }
        $count = if ($bits -eq 16) { 9216 } else { 13824 }
        $unit = if ($bits -eq 8) { 1 } else { 2 }
        $samples = New-Object byte[] (3*$count*$unit)
        for ($frame=0; $frame -lt 3; ++$frame) {
            for ($j=0; $j -lt $count; ++$j) {
                [long]$k = $j
                if ($shift -and $j -lt 9216) { $k += [Math]::Min(95-($j%96),$frame*$shift) }
                if ($bits -eq 16) { $v = ($k*1151+23) -band 65535 }
                else { $v = ($k*1237+(($k*$k*31) -shr 8)) % 1021 }
                $at = ($frame*$count+$j)*$unit
                $samples[$at] = $v -band 255
                if ($unit -eq 2) { $samples[$at+1] = $v -shr 8 }
            }
        }
        $src = Join-Path $dir "$label.yuv"
        $encoded = Join-Path $dir "$label.vheng"
        $decoded = Join-Path $dir "$label-restored.yuv"
        [IO.File]::WriteAllBytes($src,$samples)
        & $Exe --compress $src $encoded 96x96 $format 30
        if ($LASTEXITCODE) { throw "Reference encode failed for $label" }
        $regionalDigests[$label] = (Get-ReferenceDigest $encoded)
        & $Exe --decompress $encoded $decoded
        if ($LASTEXITCODE -or (Get-FileHash $src).Hash -ne (Get-FileHash $decoded).Hash) { throw "Reconstruction mismatch for $label" }
        if ($bits -eq 8 -and !$shift) {
            $archive = [IO.File]::ReadAllBytes($encoded)
            $opening = 31+$archive[14]+8+3+8720  # Four luma pairs and two chroma pairs
            foreach ($badCommand in 8,133,136) {
                $archive[$opening] = $badCommand
                [IO.File]::WriteAllBytes($bad,$archive)
                Test-ArchiveRejection 'bad group opening'
            }
            $archive[$opening] = 128
            [Text.Encoding]::ASCII.GetBytes('TP801').CopyTo($archive,0)
            [IO.File]::WriteAllBytes($bad,$archive)
            Test-ArchiveRejection 'obsolete byte stream'
        }
    }
    & (Join-Path $PSScriptRoot 'regions.ps1')
    # Pin the entire two-group file, including the one-frame tail and both value packets.
    $src = Join-Path $PSScriptRoot 'depth-demo-32x24-gray16le.yuv'
    $encoded = Join-Path $dir 'known.vheng'
    $decoded = Join-Path $dir 'known-restored.yuv'
    & $Exe --compress $src $encoded 32x24 gray16le 30
    if ($LASTEXITCODE -or (Get-ReferenceDigest $encoded) -ne '9D9223C5554207FCC20765DDDCE463D3E0717A0E19F7967D08E7C45588BE469C') { throw 'Depth archive mismatch' }
    & $Exe --decompress $encoded $decoded
    if ($LASTEXITCODE -or (Get-FileHash -LiteralPath $decoded).Hash -ne (Get-FileHash -LiteralPath $src).Hash) { throw 'Depth demo reconstruction mismatch' }
    & (Join-Path $PSScriptRoot 'format80_422.ps1') -Exe $Exe -Directory $dir -Sensors:$Sensors
    # Always run the structural and reconstruction checks before comparing the six complete archives.
    $referencePath=Join-Path $PSScriptRoot 'regional166.csv'
    $pins = Import-Csv -LiteralPath $referencePath
    $mismatches = foreach ($label in $regionalDigests.Keys) {
        $pin = @($pins | Where-Object { $_.Name -eq $label })
        if ($pin.Count -ne 1 -or $pin[0].SHA256 -ne $regionalDigests[$label]) {
            "$label,$($regionalDigests[$label])"
        }
    }
    if ($mismatches) { throw ("Regional archive digests require review:`n" + ($mismatches -join "`n")) }
    Write-Output 'Format 80 passed all native sample comparisons.'
} finally {
    Get-ChildItem -LiteralPath $dir -File | Remove-Item
    [IO.Directory]::Delete($dir)
}






