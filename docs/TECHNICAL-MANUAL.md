# Technical manual

## Deployment and compatibility

**Compatibility.** Use Windows x64 with AVX2, BMI2 and POPCNT for this build. Keep the matching reader for every previous archive, including [Format 50 RC7](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc7). RC8 writes and reads Format 80. To migrate, restore with the original reader, confirm the layout, encode a new archive and compare the two raw outputs before retiring anything.

Extract the executable with avcodec-62.dll, avformat-62.dll, avutil-60.dll and swresample-6.dll. The CLI reads media through these libraries. No external FFmpeg executable is required for the codec. Keep enough space for full-size raw output, which can be much larger than the input. The larger 8K test restored 158,356,684,800 bytes. Median peak encoder working set on that input was about 19.9 GB, compared with about 1.22 GB during decoding.

## Reconstruction and ordering

The encoder collects frames into independent groups of up to 48. It evaluates spatial and temporal prediction using the preceding reconstructed frame within the group. The first frame establishes an origin. Motion compensation can use fractional displacement. Encoding can prepare independent groups concurrently and publishes them in input order.

Within an eligible region, horizontal, vertical and diagonal differences classify the causal neighbourhood. The median predictor uses the left, top and upper-left positions. A two-column offset between adjacent rows leaves the upper-right value available to the next row. Eight rows can advance together without looking ahead to an unreconstructed neighbour. The staggered route requires AVX2 and BMI2 and is compiled with POPCNT. Do not assume a portable fallback for unsupported processors.

Paired outcomes indicate which residuals are nonzero. The direct representation uses fitted distributions where selected. Full-resolution split chroma retains adaptive coding. Compiled magnitude tables and adaptive signs reconstruct the nonzero residuals. The writer emits staggered records directly while preserving the order used to price future prediction choices.

Grayscale groups can use native samples or palette indices. The palette can use spatial or stationary prediction. These modes do not use the eight-row colour loop. Output restoration reassembles native component order, including applicable sample alignment and packing.

## Building from source

The source release includes both reference tables, the matching FFmpeg SDK and four runtime DLLs. The repository checkout omits the DLLs and SDK headers and libraries. Copy those from the source release before building a checkout. Leave the tables in place. Build.ps1 checks their digests and embeds them using objcopy.

Install the UCRT64 packages from an MSYS2 terminal.

~~~sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-binutils mingw-w64-ucrt-x86_64-zlib mingw-w64-ucrt-x86_64-nlohmann-json
~~~

From PowerShell in the source root, run the builds separately.

~~~powershell
.\Build.ps1 -CompileChecks
.\build\review\VHENG.exe --version
.\Build.ps1 -Sensors -CompileChecks
~~~

The default compiler is under C:\msys64\ucrt64\bin. Pass -Compiler and -FfmpegSdk to change the paths. Developer diagnostics use VHENG_SENSORS. The diagnostics executable goes into build\sensors. Only the ordinary executable was benchmarked. Different toolchains can produce different executable hashes.

## Validation

The compile checks exercise native round trips, packet rejection, packed inputs, partial groups and reference digests. Some fixtures compare the payload with an earlier experimental reference after checking the new format byte separately. This is a test convention only. Do not edit archives.

[Build record](BUILD_RESULT.txt) · [Archive syntax](FORMAT_CURRENT.md) · [Sample verification](BEGINNERS-GUIDE.md) · [Third-party notices](THIRD_PARTY.txt)
