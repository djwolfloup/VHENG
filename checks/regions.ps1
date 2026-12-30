# 33x49 exercises odd right and bottom edges. The three groups exercise shifted, padded and clean words.
foreach ($case in @(
    @('yuv422p',3283), @('yuv444p',4851), @('yuyv422',3332),
    @('yuv420p10le',4934), @('yuv422p10le',6566), @('yuv444p10le',9702),
    @('yuva444p10le',12936), @('gray10le',3234), @('gray16be',3234), @('gray16le',3234),
    @('gray',1617), @('rgb24',4851), @('grayf32le',6468), @('yuv422p12le',6566)
)) {
    $format = $case[0]
    $ten = $format.EndsWith('10le')
    $frameSize = $case[1]
    $source = Join-Path $dir "region-$format.yuv"
    $packet = Join-Path $dir "region-$format.vheng"
    $dest = Join-Path $dir "region-$format-out.yuv"
    $data = New-Object byte[] (97*$frameSize)
    if ($format -like 'gray16*') {
        # Native words, then two constant palette groups with a one-frame tail.
        (New-Object Random 317).NextBytes($data)
        [Array]::Clear($data,48*$frameSize,49*$frameSize)
    } elseif ($ten) {
        $data[0] = 252
        $data[48*$frameSize+1] = 128
        $data[96*$frameSize-1] = 128
        $data[-2] = 255
        $data[-1] = 3
    } else {
        (New-Object Random 317).NextBytes($data)
    }
    [IO.File]::WriteAllBytes($source,$data)
    & $Exe --compress $source $packet 33x49 $format 30
    if ($LASTEXITCODE) {throw "Regional encode failed for $format"}
    $stream = [IO.File]::ReadAllBytes($packet)
    $magic = switch -Wildcard ($format) {
        'gray16*'    { 'D4C17' }
        'yuv444p'    { 'V4167'; break }
        'yuv444p10le' { 'T4167'; break }
        '*10le'      { 'T4166' }
        'grayf32le'  { 'V4166' }
        'yuv422p12le' { 'W4P08' }
        default      { 'V4166' }
    }
    if ([Text.Encoding]::ASCII.GetString($stream,0,5) -ne $magic) {throw "Wrong regional dispatch for $format"}
    $offset = 31 + $stream[14]
    foreach ($mode in 2,1,0) {
        if ($ten -and ($stream[$offset+8] -band 3) -ne $mode) {throw "Wrong regional storage for $format"}
        if ($format -eq 'yuva444p10le' -and $mode -eq 1) {
            # 18 packet roles require 36 bits. The fifth selector byte has four unused bits.
            $invalid = $stream.Clone()
            $invalid[$offset+13] = $invalid[$offset+13] -bor 16
            [IO.File]::WriteAllBytes($bad,$invalid)
            Test-ArchiveRejection 'unused high selector bits in padded alpha group'
        }
        $offset += 8 + [BitConverter]::ToUInt64($stream,$offset)
    }
    if ($offset -ne $stream.Length) {throw 'Incorrect regional group sizes'}
    & $Exe --decompress $packet $dest
    if ($LASTEXITCODE -or (Get-FileHash $source).Hash -ne (Get-FileHash $dest).Hash) {throw "Regional mismatch for $format"}
    if ($format -like 'gray16*') {
        $first = 31 + $stream[14] + 8
        $stream[$first+1] = $stream[$first+1] -bor 48
        [IO.File]::WriteAllBytes($bad,$stream)
        Test-ArchiveRejection 'invalid lower grayscale packet width'
    }
    if ($format -eq 'yuv444p10le') {
        $first = 31 + $stream[14] + 8
        $stream[$first+2] = $stream[$first+2] -bor 48
        [IO.File]::WriteAllBytes($bad,$stream)
        Test-ArchiveRejection 'invalid lower region packet width'
    }
}


