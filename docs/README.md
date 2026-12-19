# VHENG · Lossless video sample compression

**Format 50 RC6 · Windows x64 · User build A12C2EB0 · 18 December 2026**

Executable SHA-256 `a12c2eb04c3a7c8a688c152882bd8e1fa9599929c46cc88c0219460f448c36c9`

VHENG is a lossless codec for decoded video samples and grayscale sequences. It writes a `.vheng` archive and restores the samples as tightly packed raw frames. The program selects an input layout once, encodes groups of up to 48 frames independently and writes them in order.

Keep the original media for audio, subtitles, other tracks, rotation information and the original container. Compare a raw source directly with the restored file. For a container, compare with the active samples from the same source decoder.

[RC6 release notes](RELEASE-NOTES.md) · [Operating guide](BEGINNERS-GUIDE.html) · [Guide PDF](BEGINNERS-GUIDE.pdf) · [Technical manual](TECHNICAL-MANUAL.html) · [Benchmark tables](BENCHMARKS.html) · [Documentation index](FORMAT_INDEX.md)

## Seven 1080p videos with at least 386 frames

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

![Total archive size and mean encode and decode seconds for the seven 1080p videos](figures/video-386.svg)

RC6 took **5.16% longer to decode than FFV1** on average across the seven videos.

These are all seven videos with at least 386 frames in the main suite. The 398-frame camera recording and six 600-frame UVG clips are 8-bit 4:2:0. The comparison averages three-run medians per input on an Intel Core i9-11900K. FFV1 ran in earlier sessions on the same host. The two 8K recordings have a separate report.

[Seven-video brief](VIDEO-386.pdf) · [Per-file results](VIDEO-386.csv) · [Full comparison](BENCHMARKS.html) · [8K supplement](8K.html)

## Try the installed program

Extract the Windows package. Keep the four supplied DLLs next to `VHENG.exe`. Run these commands in PowerShell from the extracted directory. Use fresh destination names.

~~~powershell
.\VHENG.exe --compress .\checks\depth-demo-32x24-gray16le.yuv demo.vheng 32x24 gray16le 30
.\VHENG.exe --info demo.vheng
.\VHENG.exe --decompress demo.vheng restored.yuv
Get-FileHash -Algorithm SHA256 -LiteralPath .\checks\depth-demo-32x24-gray16le.yuv, .\restored.yuv
~~~

Both raw files should contain 75,264 bytes and have the same SHA-256 digest.

`5b528e42e53eb8c90178c0df68639ed28511be0722821af35b6c598a66e0566e`

This build writes 1,116 bytes for the demo. Its 49 frames exercise one full group and a final group of one frame. The archive SHA-256 is

`882d2f986f59be090e956ee42db8e93c0b32721e255a5dce598b8670bbb5f06b`

## Input and output

~~~powershell
.\VHENG.exe --formats
.\VHENG.exe --compress input.mov video.vheng
.\VHENG.exe --info video.vheng
.\VHENG.exe --decompress video.vheng video.raw
.\VHENG.exe --compress studio.yuv studio.vheng 1920x1080 yuv422p10le 30000/1001
~~~

Start without arguments for the folder menu. For raw batches, supply a filename map named `vheng-yuv.json` in each input folder. The [UVG example](evidence/vheng-yuv.json) covers six 1080p files. Use `--info` for a header check and `--decompress` for a complete read. The ratio compares raw frame bytes with the complete archive.

## Supported layouts

The [current build](FORMAT50-UPDATE.md) enumerates 251 software pixel formats. It handles 4:2:0, 4:2:2, 4:4:4, grayscale, packed and planar RGB, alpha and storage-oriented layouts. Container decoding depends on the bundled FFmpeg libraries. Keep the corresponding reader with an archive. The number 50 alone cannot distinguish every development grammar.


| Signature | Layouts | Coding domain |
| --- | --- | --- |
| QB016 | 45 | 8-bit components, including packed 4:2:2 and 8-bit Bayer |
| QQ016 | 34 | 10-bit components stored in words, including P010 |
| QD016 | 2 | 16-bit grayscale, in either byte order |
| QW016 | 108 | Other addressable integer words through 16 bits |
| QS016 | 62 | Active bytes of remaining layouts, including packed bit fields, floating point and indexed images |

## RC6 verification

The RC6 user build completed **171 lossless round trips on 57 inputs**. Every decoded length and SHA-256 matched the native source. All three runs of each input produced the same archive length and SHA-256. The installed encoder used 48-frame groups with diagnostics off.

The main comparison covers **48 videos and seven grayscale sequences**. [Test Videos 2 and 3](8K.html) have a separate 8K report. All headline sizes, counts of wins, mean times and throughput figures below exclude them. Each FFV1, x264 and JPEG XL result comes from the frozen comparison records for the same source hash.

## Archive size

| Inputs | Reference | RC6 smaller | RC6 bytes | Reference bytes | Saved |
| --- | --- | ---: | ---: | ---: | ---: |
| All 55 | FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| Video | FFV1 | 48/48 | 6,309,073,551 | 6,572,332,326 | 4.01% |
| Video | x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| Grayscale | FFV1 | 7/7 | 302,154,315 | 344,283,305 | 12.24% |
| Grayscale | JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |

Each input contributes one complete archive per codec. Savings divide the total bytes saved by the corresponding reference total. The video and grayscale rows partition the first row. The x264 rows cover video, and JPEG XL effort 9 covers grayscale. JPEG XL was smaller on CT colonography and the 448-slice brain MRI.

## Processing time by length

Each time pair gives **encode / decode seconds per input**. For each input and codec, take the median of three encodes and the median of three decodes separately. Average those medians within a row, giving each input equal weight. The 386-frame boundary is a reporting rule. The codec still starts a group every 48 frames.

| Material | Frames | Files | RC6 (s) | FFV1 (s) | Other | Other (s) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 41 | 3.156 / 3.061 | 1.254 / 1.433 | x264 | 2.029 / 0.861 |
| Video | 386+ | 7 | 11.492 / 9.052 | 9.192 / 8.608 | x264 | 15.084 / 4.561 |
| Grayscale | Under 386 | 2 | 0.246 / 0.214 | 0.120 / 0.123 | JPEG XL 9 | 14.082 / 1.032 |
| Grayscale | 386+ | 5 | 1.447 / 1.247 | 1.408 / 0.895 | JPEG XL 9 | 114.451 / 5.872 |

On the seven longer videos, RC6 averaged 9.052 seconds to decode, compared with 8.608 for FFV1 and 4.561 for x264. RC6 encoded these files in less time than x264 on average. On the 41 shorter videos, both reference codecs were faster in both directions. All nine 10-bit videos are in this shorter set.


[Benchmark report](BENCHMARKS.html) · [8K results](8K.html) · [Individual trials](evidence/runs.csv) · [Timing groups](evidence/timings.csv)

## Building the source

Use Windows x64, MSYS2 UCRT64 GCC with C++20, zlib development files, nlohmann/json headers, the matching FFmpeg SDK and runtime DLLs. The default compiler is `C:\msys64\ucrt64\bin\g++.exe`. Run from the source root.

~~~powershell
.\Build.ps1 -CompileChecks
.\Build.ps1 -Install
~~~

The first command tests the review build. Installation also runs the checks and verifies the executable digest. `-Sensors -CompileChecks` builds a separate developer executable. Installation rejects `-Sensors`. A fresh compilation can have a different executable hash. Check the demonstration archive and restored source separately.

See [build verification](BUILD_RESULT.txt), [stream specification](FORMAT_CURRENT.md), [development summary](PROJECT.md), [dependency notices](THIRD_PARTY.txt) and [SHA-256 manifest](SHA256SUMS.txt).
