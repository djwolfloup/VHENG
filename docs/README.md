# VHENG · Lossless video sample compression

**Format 50 · Windows x64 · User build F829E00B · 18 December 2026**

Executable SHA-256 `f829e00b6ae3efff4d00172483fbde3c5ae6c87cdb1bbb00f378503635adbd66`

VHENG is a lossless codec for decoded video samples and grayscale sequences. It writes a `.vheng` archive and restores the samples as tightly packed raw frames. The program selects an input layout once, encodes groups of up to 48 frames independently and writes them in order.

Keep the original media for audio, subtitles, other tracks, rotation information and the original container. Compare a raw source directly with the restored file. For a container, compare with the active samples from the same source decoder.

[Operating guide](BEGINNERS-GUIDE.html) · [Guide PDF](BEGINNERS-GUIDE.pdf) · [Technical manual](TECHNICAL-MANUAL.html) · [Benchmark tables](BENCHMARKS.html) · [Documentation index](FORMAT_INDEX.md)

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

## Measurements

All 55 inputs were encoded and decoded three times per applicable codec. All 165 VHENG reconstructions matched the input hashes. Every VHENG archive repeated byte for byte. External results use FFV1 level 3, lossless x264 or lossless JPEG XL effort 9 on the indicated material.


| Reference | Smaller files | VHENG bytes | Reference bytes | Saved |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |


| Reference | VHENG encode | Ref. encode | VHENG decode | Ref. decode |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 212.526 | 123.020 | 227.094 | 123.747 |
| x264 | 204.842 | 188.792 | 219.082 | 67.222 |
| JPEG XL 9 | 7.683 | 600.421 | 8.012 | 31.423 |

Times are sums of per-input medians in seconds. Each row uses only the inputs tested with that reference. Smaller files counts strict VHENG wins. Savings use total reference bytes as the denominator.

### Six 600-frame UVG sequences

These six inputs are included in the totals above. They supply thirteen groups each, compared with two for a 96-frame clip.


| Reference | Smaller files | VHENG bytes | Reference bytes | Saved |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 6/6 | 3,651,429,522 | 3,697,372,784 | 1.24% |
| x264 | 6/6 | 3,651,429,522 | 3,956,561,238 | 7.71% |


| Reference | VHENG encode | Ref. encode | VHENG decode | Ref. decode |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 70.074 | 60.177 | 64.769 | 54.019 |
| x264 | 70.074 | 99.202 | 64.769 | 30.418 |

Times are sums of per-input medians in seconds. Each row uses only the inputs tested with that reference. Smaller files counts strict VHENG wins. Savings use total reference bytes as the denominator.

The comparisons describe this test set and hardware. Some titles occur in multiple pixel layouts. Timings combine sessions. The [complete results](BENCHMARKS.md) include size and speed trade-offs, settings, input identities and per-title medians. The [trial records](evidence/runs.csv) preserve all 495 primary measurements.

**UVG source.** A. Mercat, M. Viitanen and J. Vanne, [UVG dataset: 50/120fps 4K sequences for video codec analysis and development](https://doi.org/10.1145/3339825.3394937), ACM MMSys, 2020. These runs use the [Ultra Video Group 1080p downloads](https://ultravideo.fi/dataset.html). The provider lists [CC BY-NC 3.0](https://creativecommons.org/licenses/by-nc/3.0/). The listed ReadySetGo sequence has the local filename stem ReadySteadyGo. This package includes measurements and source hashes. Obtain the footage from the provider.

## Building the source

Use Windows x64, MSYS2 UCRT64 GCC with C++20, zlib development files, nlohmann/json headers, the matching FFmpeg SDK and runtime DLLs. The default compiler is `C:\msys64\ucrt64\bin\g++.exe`. Run from the source root.

~~~powershell
.\Build.ps1 -CompileChecks
.\Build.ps1 -Install
~~~

The first command tests the review build. Installation also runs the checks and verifies the executable digest. `-Sensors -CompileChecks` builds a separate developer executable. Installation rejects `-Sensors`. A fresh compilation can have a different executable hash. Check the demonstration archive and restored source separately.

See [build verification](BUILD_RESULT.txt), [stream specification](FORMAT_CURRENT.md), [development summary](PROJECT.md), [dependency notices](THIRD_PARTY.txt) and [SHA-256 manifest](SHA256SUMS.txt).

