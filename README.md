# VHENG

[![Windows build and exact reconstruction](https://github.com/djwolfloup/VHENG/actions/workflows/verify.yml/badge.svg?branch=main)](https://github.com/djwolfloup/VHENG/actions/workflows/verify.yml)

**Lossless video and grayscale compression · Windows x64 · C++20 · Format 50 RC7**

VHENG compresses decoded video samples and grayscale sequences losslessly. It accepts video files through FFmpeg or raw frames with a declared layout. Decoding restores tightly packed image samples. Keep the original for audio, subtitles, container metadata and the original compressed stream.

[Windows x64](https://github.com/djwolfloup/VHENG/releases/download/format50-rc7/VHENG-Format50-RC7-windows-x64.zip) · [Pre-release](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc7) · [Project site](https://djwolfloup.github.io/VHENG/) · [SHA-256](https://github.com/djwolfloup/VHENG/releases/download/format50-rc7/SHA256SUMS.txt)

On **55 non-8K inputs**, RC7 produced a smaller file than FFV1 Fast-32 every time. It used **5.08% fewer bytes** overall. Across 48 videos it used **12.55% fewer bytes** than lossless x264. Across seven grayscale sequences it used **2.61% fewer bytes** than JPEG XL at effort 9. The [two 8K recordings](docs/8K.md) are reported separately.

## Quick start

Extract the Windows ZIP and keep the DLLs beside the executable. Use a new destination for each output.

~~~powershell
.\VHENG.exe --compress input.mov capture.vheng
.\VHENG.exe --info capture.vheng
.\VHENG.exe --decompress capture.vheng capture.raw
~~~

**Archive compatibility.** Format 50 alone does not establish compatibility. RC7 checks the stream signature and named pixel format. Keep the matching decoder for older archives and verify restored samples before migrating. Use a fresh destination for each command.

## Benchmark record

Use the median elapsed time and median complete archive bytes for each input and codec. Sum these medians over matching inputs before computing ratios. MB and GB are decimal. Timing includes application launch, file I/O and writing raw output. Preparation and SHA-256 verification are outside the timing interval. Shorter times are better.

RC7 and FFV1 Fast-32 each have three new runs. Lossless x264 and JPEG XL each have five stored runs from earlier sessions. The main comparison excludes both 8K recordings. Different layouts of a title count as separate inputs.



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|6,608.518|183.722|89.823|
|FFV1 Fast-32|6,962.513|46.495|51.315|



All 171 RC7 runs and 171 Fast-32 runs matched the SHA-256 of their respective raw inputs. Both codecs produced one repeatable archive digest per input. The 285 reference runs also have matching restored hashes. These checks cover the 57 benchmark inputs. The format inventory is larger than the tested set.

## Documentation

- [Operating guide](docs/BEGINNERS-GUIDE.md) · [PDF](docs/BEGINNERS-GUIDE.pdf)
- [Technical manual](docs/TECHNICAL-MANUAL.md) · [PDF](docs/TECHNICAL-MANUAL.pdf)
- [Format and packet specification](docs/FORMAT_CURRENT.md) · [Supported layouts](docs/FORMAT50-UPDATE.md)
- [Benchmarks](docs/BENCHMARKS.md) · [PDF](docs/BENCHMARKS.pdf) · [Median results](docs/evidence/summary.csv)
- [Seven longer 1080p videos](docs/VIDEO-386.html) · [PDF](docs/VIDEO-386.pdf) · [CSV](docs/VIDEO-386.csv)
- [8K supplement](docs/8K.md) · [PDF](docs/8K.pdf) · [Trials](docs/8K-RUNS.csv)
- [Release notes](docs/RELEASE-NOTES.md) · [Project](docs/PROJECT.md) · [Build record](docs/BUILD_RESULT.txt)
- [Evidence guide](docs/evidence/README.md) · [Raw input manifest](docs/evidence/inputs.csv) · [Third-party notices](docs/THIRD_PARTY.txt)

## Build

Use MSYS2 UCRT64 GCC with C++20, zlib development headers, nlohmann/json and the matching FFmpeg SDK. Place the matching DLLs alongside `Build.ps1`. Run `.\Build.ps1` to produce `build\review\VHENG.exe`. See the technical manual for deployment and verification.

## Review and contact

The ongoing priority is to **reduce decode time** while preserving compression and exact reconstruction. Independent review is welcome. Please [report issues or share reproduction results](https://github.com/djwolfloup/VHENG/issues) with the input format, hardware and commands used.

[The author](https://github.com/djwolfloup) is available for hire in software development, data management and automation.
