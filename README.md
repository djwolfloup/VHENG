# VHENG

[![Windows build and exact reconstruction](https://github.com/djwolfloup/VHENG/actions/workflows/verify.yml/badge.svg?branch=main)](https://github.com/djwolfloup/VHENG/actions/workflows/verify.yml)

**Lossless video and grayscale compression for Windows x64** · C++20 · [Format 50 RC6](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc6) · Pre-release

VHENG stores decoded image samples in a `.vheng` archive and restores them as tightly packed raw frames. It accepts video containers through FFmpeg and raw sequences with an explicit layout. VHENG recognizes 251 pixel formats, including 8-bit and 10-bit YUV, RGB, RGBA and 16-bit grayscale. Independent groups of up to 48 frames let the encoder and decoder work on several parts of a sequence at once.

**[Download for Windows x64](https://github.com/djwolfloup/VHENG/releases/download/format50-rc6/VHENG-Format50-RC6-windows-x64.zip)** · [Source with FFmpeg SDK](https://github.com/djwolfloup/VHENG/releases/download/format50-rc6/VHENG-Format50-RC6-source.zip) · [Offline manuals](https://github.com/djwolfloup/VHENG/releases/download/format50-rc6/VHENG-Format50-RC6-docs.zip) · [SHA-256 checksums](https://github.com/djwolfloup/VHENG/releases/download/format50-rc6/SHA256SUMS.txt)

[Project website](https://djwolfloup.github.io/VHENG/) · [Operating guide](https://djwolfloup.github.io/VHENG/BEGINNERS-GUIDE.html) · [Interactive benchmarks](https://djwolfloup.github.io/VHENG/#compare) · [Technical manual](https://djwolfloup.github.io/VHENG/TECHNICAL-MANUAL.html)

[Supported pixel formats](docs/FORMAT50-UPDATE.md) · [Full benchmark report](docs/BENCHMARKS.md) · [Benchmark records](https://github.com/djwolfloup/VHENG/releases/download/format50-rc6/VHENG-Format50-RC6-benchmarks.zip)

## Main benchmark suite

The main comparison includes 48 videos and seven grayscale sequences. The two 8K recordings have a [separate report](docs/8K.md). All 171 runs of RC6 build A12C2EB0 across the 57 inputs reproduced the native samples exactly.

| Inputs | Reference | RC6 smaller | RC6 bytes | Reference bytes | Saved |
| --- | --- | ---: | ---: | ---: | ---: |
| All 55 | FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| Video | FFV1 | 48/48 | 6,309,073,551 | 6,572,332,326 | 4.01% |
| Video | x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| Grayscale | FFV1 | 7/7 | 302,154,315 | 344,283,305 | 12.24% |
| Grayscale | JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |

Each input contributes one complete archive per codec. Savings divide the total bytes saved by the corresponding reference total. The video and grayscale rows partition the first row. The x264 rows cover video, and JPEG XL effort 9 covers grayscale. JPEG XL was smaller on CT colonography and the 448-slice brain MRI.

## What changed in RC6

**Current Windows build F4364B7A.** Parallel decoding uses a temporary sparse file where supported to reduce writes when groups finish out of order. The restored file has ordinary allocation. The published benchmark suite used RC6 build A12C2EB0.

The decoder stores probability totals, combines diagonal gradient lookups and handles errors of magnitude one directly. Groups still contain up to 48 frames. Read the [release notes](docs/RELEASE-NOTES.md) for implementation details.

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

## Processing time by length

Each time pair gives **encode / decode seconds per input**. For each input and codec, take the median of three encodes and the median of three decodes separately. Average those medians within a row, giving each input equal weight. The 386-frame boundary is a reporting rule. The codec still starts a group every 48 frames.

| Material | Frames | Files | RC6 (s) | FFV1 (s) | Other | Other (s) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 41 | 3.156 / 3.061 | 1.254 / 1.433 | x264 | 2.029 / 0.861 |
| Video | 386+ | 7 | 11.492 / 9.052 | 9.192 / 8.608 | x264 | 15.084 / 4.561 |
| Grayscale | Under 386 | 2 | 0.246 / 0.214 | 0.120 / 0.123 | JPEG XL 9 | 14.082 / 1.032 |
| Grayscale | 386+ | 5 | 1.447 / 1.247 | 1.408 / 0.895 | JPEG XL 9 | 114.451 / 5.872 |

On the seven longer videos, RC6 averaged 9.052 seconds to decode, compared with 8.608 for FFV1 and 4.561 for x264. RC6 encoded these files in less time than x264 on average. On the 41 shorter videos, both reference codecs were faster in both directions. All nine 10-bit videos are in this shorter set.

[Method and complete results](docs/BENCHMARKS.md) · [All benchmark records](https://github.com/djwolfloup/VHENG/releases/download/format50-rc6/VHENG-Format50-RC6-benchmarks.zip)

### Seven 1080p videos with at least 386 frames

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

![Total archive size and mean encode and decode seconds for the seven 1080p videos](docs/figures/video-386.svg)

RC6 took **5.16% longer to decode than FFV1** on average across the seven videos.

These are all seven videos with at least 386 frames in the main suite. The 398-frame camera recording and six 600-frame UVG clips are 8-bit 4:2:0. The comparison averages three-run medians per input on an Intel Core i9-11900K. FFV1 ran in earlier sessions on the same host. The two 8K recordings have a separate report.

[One-page results](docs/VIDEO-386.pdf) · [Seven-video CSV](docs/VIDEO-386.csv)

## Implementation and build

![How VHENG processes independent groups and restores the samples](docs/figures/pipeline.svg)

Use the [source package with dependencies](https://github.com/djwolfloup/VHENG/releases/download/format50-rc6/VHENG-Format50-RC6-source.zip) to build directly. For a Git checkout, copy `vendor\ffmpeg\include`, `vendor\ffmpeg\lib` and the four root DLLs from that package into the matching locations. GitHub's generated source snapshots contain the repository files alone.

Install MSYS2 UCRT64 GCC with C++20 support, zlib development files and nlohmann/json headers. The default compiler path is `C:\msys64\ucrt64\bin\g++.exe`. In PowerShell at the source root, run

~~~powershell
.\Build.ps1 -CompileChecks
.\build\review\VHENG.exe --help
python .\checks\range-check.py
~~~

The Python command is an optional independent check. The RC6 user executable has SHA-256 `f4364b7adabfed52b9004fc61eae6ee3bc0a6655512bd833e106b642cc0dd6f8`.

- [Stream specification](https://djwolfloup.github.io/VHENG/FORMAT_CURRENT.html) and [implementation notes](https://djwolfloup.github.io/VHENG/FORMAT50-UPDATE.html)
- [Operating guide PDF](https://djwolfloup.github.io/VHENG/BEGINNERS-GUIDE.pdf) · [Technical manual PDF](https://djwolfloup.github.io/VHENG/TECHNICAL-MANUAL.pdf) · [Benchmark report PDF](https://djwolfloup.github.io/VHENG/BENCHMARKS.pdf)
- [Development and AI-assisted engineering](docs/PROJECT.md) · [Build verification](docs/BUILD_RESULT.txt) · [Dependency notices](THIRD_PARTY.txt)

For a [bug report](https://github.com/djwolfloup/VHENG/issues), include the build, command, pixel format, frame dimensions and observed result. Use a small shareable reproducer and remove private data.
