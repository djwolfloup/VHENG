# VHENG

[![Windows build and exact reconstruction](https://github.com/djwolfloup/VHENG/actions/workflows/verify.yml/badge.svg?branch=main)](https://github.com/djwolfloup/VHENG/actions/workflows/verify.yml)

**Lossless video and grayscale compression for Windows x64** · C++20 · [Format 50 RC5](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc5) · Pre-release

VHENG stores decoded image samples in a `.vheng` archive and restores them as tightly packed raw frames. It accepts video containers through FFmpeg and raw sequences with an explicit layout. Independent groups of up to 48 frames let the encoder and decoder work on several parts of a sequence at once.

**[Download for Windows x64](https://github.com/djwolfloup/VHENG/releases/download/format50-rc5/VHENG-Format50-RC5-windows-x64.zip)** · [Source with FFmpeg SDK](https://github.com/djwolfloup/VHENG/releases/download/format50-rc5/VHENG-Format50-RC5-source.zip) · [Offline manuals](https://github.com/djwolfloup/VHENG/releases/download/format50-rc5/VHENG-Format50-RC5-docs.zip) · [SHA-256 checksums](https://github.com/djwolfloup/VHENG/releases/download/format50-rc5/SHA256SUMS.txt)

[Project website](https://djwolfloup.github.io/VHENG/) · [Operating guide](https://djwolfloup.github.io/VHENG/BEGINNERS-GUIDE.html) · [Interactive benchmarks](https://djwolfloup.github.io/VHENG/#compare) · [Technical manual](https://djwolfloup.github.io/VHENG/TECHNICAL-MANUAL.html)

## What's new in RC5

- **Input support.** Full-height chroma for 8-bit and 10-bit 4:2:2, additional integer formats and a storage-row path for irregular layouts. Run `.\VHENG.exe --formats` for the 251 software pixel formats recognized by this build.
- **Grayscale coding.** Each 16-bit group can use native values, spatial palette indices or indices predicted from the same position in the preceding frame. Selection includes the cost of the palette.
- **CPU dispatch.** Supported kernels use AVX2 or AVX-512 when available. Portable implementations cover other CPUs and image edges. The distributed executable has developer instrumentation disabled.
- **Benchmark coverage.** The [report](https://djwolfloup.github.io/VHENG/BENCHMARKS.html) now includes 4:2:2, six 600-frame UVG sequences, per-input timings, archive composition and a verifier for the recorded results.

Use the matching reader for earlier archives. The [RC4 release](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc4) remains available. See the [change log](CHANGELOG.md) for the revision details.

## Verify the download

On pushes to `main` and on pull requests, [GitHub Actions](https://github.com/djwolfloup/VHENG/actions/workflows/verify.yml) builds the Windows x64 user executable from source and checks exact reconstruction, reference archive hashes and malformed input handling. It also compares the range coder with an independent Python implementation. The badge reports the latest run on `main`.

Extract the Windows ZIP to a fresh directory. Leave the four DLLs beside `VHENG.exe`. Open PowerShell there and run the included 49-frame example.

~~~powershell
.\VHENG.exe --compress .\checks\depth-demo-32x24-gray16le.yuv demo.vheng 32x24 gray16le 30
.\VHENG.exe --info demo.vheng
.\VHENG.exe --decompress demo.vheng restored.yuv
Get-FileHash -Algorithm SHA256 -LiteralPath .\checks\depth-demo-32x24-gray16le.yuv, .\restored.yuv
~~~

The two raw files should have the same SHA-256 and each contain 75,264 bytes. The demo archive is 1,116 bytes. [Reference digests and instructions](docs/BEGINNERS-GUIDE.md) cover both the archive and the restored frames.

For a video file or a raw 10-bit sequence, supply a fresh output path.

~~~powershell
.\VHENG.exe --compress input.mov clip.vheng
.\VHENG.exe --decompress clip.vheng clip.raw
.\VHENG.exe --compress studio.yuv studio.vheng 1920x1080 yuv422p10le 30000/1001
~~~

**What is preserved.** Verify container input against the active samples produced by the same source decoder. Decoding restores raw samples. Retain the original for audio, subtitles, rotation, metadata, other tracks and the source bitstream. Scan measurements cover stored image values only. Keep the corresponding acquisition files.

## Benchmark results

**[8K addendum](https://djwolfloup.github.io/VHENG/8K.html)** · Test Videos 2 and 3, three trials per codec. Across 5,742 frames, VHENG produced 61,303,267,617 bytes. Its combined size was 10.79% smaller than FFV1 and 5.94% smaller than lossless x264. All 18 reconstructions matched. The original 55-input totals below are unchanged.

The suite contains **55 inputs and 10,545 frames or slices**. All 495 timed runs matched the input byte count and SHA-256 after decoding. Each input was measured three times with VHENG, FFV1 and one additional codec. Some titles appear in multiple layouts.

| Matched reference | Smaller VHENG archives | VHENG bytes | Reference bytes | Fewer bytes |
| --- | ---: | ---: | ---: | ---: |
| FFV1 · all inputs | 55 / 55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| H.264 lossless · x264 · video | 48 / 48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| JPEG XL lossless · effort 9 · grayscale | 5 / 7 | 302,154,315 | 310,550,206 | 2.70% |

| Matched reference | VHENG encode | Reference encode | VHENG decode | Reference decode |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 212.53 s | 123.02 s | 227.09 s | 123.75 s |
| x264 | 204.84 s | 188.79 s | 219.08 s | 67.22 s |
| JPEG XL | 7.68 s | 600.42 s | 8.01 s | 31.42 s |

Savings use total reference bytes for each matched set. Times sum each input's median elapsed seconds on an Intel Core i9-11900K across multiple sessions. FFV1 and x264 finished faster in aggregate on their respective sets. JPEG XL produced smaller files on CT-Colon and the 448-slice MR-Brain volume. The results apply to these inputs, builds and settings. Some sequences informed development.

### UVG 1080p

On six 120 fps sequences, VHENG stored 3,651,429,522 bytes, 1.24% below FFV1 and 7.71% below x264 lossless. VHENG encoded the set in 70.07 s by summed medians, compared with 60.18 s for FFV1 and 99.20 s for x264. Both references decoded faster.

[Explore each input](https://djwolfloup.github.io/VHENG/#compare) · [Download UVG records](https://github.com/djwolfloup/VHENG/releases/download/format50-rc5/VHENG-Format50-RC5-uvg.zip) · [All runs](docs/evidence/runs.csv) · [Comparison tables](docs/evidence/comparisons.csv) · [Methods and attribution](docs/BENCHMARKS.md)

Run `python .\docs\evidence\verify.py` from this checkout to check the recorded hashes, counts, medians and UVG packet totals. The [data dictionary](docs/evidence/README.md) describes the inputs and the limits of that check. The [UVG footage](https://ultravideo.fi/dataset.html) is available from its provider.

## Implementation and build

![How VHENG processes independent groups and restores the samples](docs/figures/pipeline.svg)

Use the [source package with dependencies](https://github.com/djwolfloup/VHENG/releases/download/format50-rc5/VHENG-Format50-RC5-source.zip) to build directly. For a Git checkout, copy `vendor\ffmpeg\include`, `vendor\ffmpeg\lib` and the four root DLLs from that package into the matching locations. GitHub's generated source snapshots contain the repository files alone.

Install MSYS2 UCRT64 GCC with C++20 support, zlib development files and nlohmann/json headers. The default compiler path is `C:\msys64\ucrt64\bin\g++.exe`. In PowerShell at the source root, run

~~~powershell
.\Build.ps1 -CompileChecks
.\build\review\VHENG.exe --help
python .\checks\range-check.py
~~~

The Python command is an optional independent check. The published user executable has SHA-256 `f829e00b6ae3efff4d00172483fbde3c5ae6c87cdb1bbb00f378503635adbd66`.

- [Stream specification](https://djwolfloup.github.io/VHENG/FORMAT_CURRENT.html) and [implementation notes](https://djwolfloup.github.io/VHENG/FORMAT50-UPDATE.html)
- [Operating guide PDF](https://djwolfloup.github.io/VHENG/BEGINNERS-GUIDE.pdf) · [Technical manual PDF](https://djwolfloup.github.io/VHENG/TECHNICAL-MANUAL.pdf) · [Benchmark report PDF](https://djwolfloup.github.io/VHENG/BENCHMARKS.pdf)
- [Development and AI-assisted engineering](docs/PROJECT.md) · [Build verification](docs/BUILD_RESULT.txt) · [Dependency notices](THIRD_PARTY.txt)

For a [bug report](https://github.com/djwolfloup/VHENG/issues), include the build, command, pixel format, frame dimensions and observed result. Use a small shareable reproducer and remove private data.
