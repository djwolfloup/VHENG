# VHENG — A Free Lossless Video Codec

VHENG is a C++20 codec for Windows x64 that stores decoded video samples and grayscale image sequences losslessly. It supports 8-bit planar video, 10-bit 4:2:0 video and 16-bit grayscale data. Applications under evaluation include studio master archiving, depth video and medical image compression.

**Format 50 RC4** is a pre-release for technical review -- incompatibilities, inefficiencies, and administrative/UI issues are expected in current build.

Codec is already competitive with FFV1, H.264, and JPEG XL, surpassing all in all of the author's test cases for highest compression ratio.

Discussions and planning began August 2026 -- actual work began November 2026. The code has been written by GPT Astra 6.2 and 6.3 & has NOT been full vetted and cleared of slop as of yet.

Audio, Subtitles, and similar video metadata not currently supported.

Expect audio support to be implemented once a planned Free Lossless Audio Codec (different from FLAC) is produced by same author.

[Download for Windows x64](https://github.com/djwolfloup/VHENG/releases/download/format50-rc4/VHENG-Format50-RC4-windows-x64.zip) · [Source with dependencies](https://github.com/djwolfloup/VHENG/releases/download/format50-rc4/VHENG-Format50-RC4-source.zip) · [Offline manuals](https://github.com/djwolfloup/VHENG/releases/download/format50-rc4/VHENG-Format50-RC4-docs.zip) · [Checksums](https://github.com/djwolfloup/VHENG/releases/download/format50-rc4/SHA256SUMS.txt)

## Run the included test

Extract the Windows archive, keep the four DLLs beside `VHENG.exe` and open PowerShell in the extracted directory. Use fresh output names.

~~~powershell
.\VHENG.exe --compress .\depth-demo-32x24-gray16le.yuv demo.vheng 32x24 gray16le 30
.\VHENG.exe --decompress demo.vheng restored.yuv
Get-FileHash .\depth-demo-32x24-gray16le.yuv, .\restored.yuv -Algorithm SHA256
~~~

The 49-frame sample crosses a group boundary. Both raw files should contain 75,264 bytes and have the same SHA-256 digest. The expected archive size is 1,116 bytes. The [operating guide](docs/BEGINNERS-GUIDE.md) gives both reference hashes and additional examples.

**Lossless scope.** The output is the active sample data in plane order. Keep the original container for audio, subtitles and metadata. The scan tests cover stored image values. Keep the original DICOM or NIfTI files for clinical context and acquisition records.

## Benchmark results

The test suite covers 35 inputs and 5,601 frames or slices. Each restored sequence matched the original raw byte count and SHA-256. The percentages compare the sum of complete RC4 archive sizes with the corresponding reference files.

| Input | Files | Smaller than FFV1 | Smaller than lossless x264 |
|---|---:|---:|---:|
| 8-bit 4:2:0 | 11 | 6.15% | 13.57% |
| 8-bit 4:4:4 | 10 | 9.16% | 28.80% |
| 10-bit 4:2:0 | 7 | 8.67% | 4.75% |
| 16-bit grayscale | 7 | 11.81% | No comparison |

RC4 took longer in aggregate to encode and decode than the reference configurations. Some inputs informed development. See the [per-file results and settings](docs/BENCHMARKS.md), [recorded timings and hashes](docs/evidence/runs.csv) and [development summary](docs/PROJECT.md).

## Implementation

Independent groups begin every 48 frames. Each group starts with spatial prediction, then can use the preceding frame. Video uses full-tile motion refinement down to quarter-pixel offsets. Grayscale groups can use a reversible sorted palette. A byte range coder stores prediction outcomes and signed errors.

![Group encoding and decoding](docs/figures/pipeline.svg)

- [Technical manual](docs/TECHNICAL-MANUAL.md) and [PDF](docs/TECHNICAL-MANUAL.pdf)
- [Operating guide PDF](docs/BEGINNERS-GUIDE.pdf)
- [Format 50 stream reference](docs/FORMAT_CURRENT.md)
- [Third-party dependency notices](THIRD_PARTY.txt)

## Build from source

The [RC4 source package](https://github.com/djwolfloup/VHENG/releases/download/format50-rc4/VHENG-Format50-RC4-source.zip) contains the matching FFmpeg SDK and runtime libraries. GitHub’s automatic source archives contain the repository files only. To build this checkout, copy `vendor\ffmpeg\include` and `vendor\ffmpeg\lib` into the corresponding paths and the four DLLs into the repository root from the RC4 source package. Alternatively, build directly in that extracted package.

Install the MSYS2 UCRT64 C++20 compiler, zlib development files and nlohmann/json headers. The default compiler is `C:\msys64\ucrt64\bin\g++.exe`. From the source root, run

~~~powershell
.\Build.ps1 -CompileChecks
.\build\review\VHENG.exe --help
python .\checks\range-check.py
~~~

The last command is an optional independent arithmetic check. RC4 reads the QB016, QQ016 and QD016 signatures with format version 50. Keep the matching reader for older archives.
