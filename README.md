# VHENG

**Format 80 RC8** · Lossless video sample compression · Windows x64 · Pre-release

**46% less CPU time to decode than FFV1 Fast-32.** Across 55 non-8K inputs, VHENG used 366.42 CPU seconds versus 679.25 for FFV1. Across two 8K recordings, it used 48.07% less CPU time. Lower CPU demand could reduce energy use during repeated restoration. Electrical power and energy were not measured.

VHENG archives decoded video and grayscale samples and restores tightly packed raw frames. Keep the original file for audio, subtitles, container metadata, timing details and any calibration or clinical information.

[Windows x64](https://github.com/djwolfloup/VHENG/releases/download/format80-rc8/VHENG-Format80-RC8-windows-x64.zip) · [Source + SDK](https://github.com/djwolfloup/VHENG/releases/download/format80-rc8/VHENG-Format80-RC8-source.zip) · [Offline manuals](https://github.com/djwolfloup/VHENG/releases/download/format80-rc8/VHENG-Format80-RC8-docs.zip) · [Benchmark data](https://github.com/djwolfloup/VHENG/releases/download/format80-rc8/VHENG-Format80-RC8-benchmarks.zip) · [SHA-256](https://github.com/djwolfloup/VHENG/releases/download/format80-rc8/SHA256SUMS.txt)

**Compatibility.** Use Windows x64 with AVX2, BMI2 and POPCNT for this build. Keep the matching reader for every previous archive, including [Format 50 RC7](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc7). RC8 writes and reads Format 80. To migrate, restore with the original reader, confirm the layout, encode a new archive and compare the two raw outputs before retiring anything.

## Try it

Extract the Windows package with the four DLLs beside VHENG.exe. Open PowerShell in that folder and use fresh filenames.

~~~powershell
.\VHENG.exe --version
.\VHENG.exe --compress input.mov capture.vheng
.\VHENG.exe --info capture.vheng
.\VHENG.exe --decompress capture.vheng capture.raw
~~~

The [operating guide](docs/BEGINNERS-GUIDE.md) includes a 49-frame example, expected output and a hash check. Keep the reported geometry and pixel format with the raw file.

## Results

Across 55 non-8K inputs, summed median decode time fell from **89.82 s in RC7 to 42.04 s in RC8**. Archives grew 1.53% against RC7. Against FFV1 Fast-32, RC8 used 3.64% fewer bytes and 18.07% less decode time. Encoding took 2.51 times as long as FFV1. These measurements describe one Windows system.

[Operating guide](docs/BEGINNERS-GUIDE.md) · [Benchmarks](docs/BENCHMARKS.md) · [8K results](docs/8K.md) · [Technical manual](docs/TECHNICAL-MANUAL.md) · [Archive format](docs/FORMAT_CURRENT.md) · [Layout inventory](docs/FORMAT80-UPDATE.md) · [Release notes](docs/RELEASE-NOTES.md)

## Build and review

Use the source package for the complete SDK. Run `.\Build.ps1 -CompileChecks` in PowerShell with MSYS2 UCRT64 GCC, zlib and nlohmann/json installed. The technical manual covers a repository checkout and the optional sensor build.

Independent review is welcome. Please [report issues](https://github.com/djwolfloup/VHENG/issues) with the CPU, input layout, command and expected result. Remove sensitive details before sharing. [The author](https://github.com/djwolfloup) is available for hire in software development, data management and automation.

[Release history](CHANGELOG.md) · [Third-party notices](THIRD_PARTY.txt)
