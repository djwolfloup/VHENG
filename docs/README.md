# VHENG · Windows x64

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

## Inputs and restoration

VHENG compresses decoded video samples and grayscale sequences losslessly. It accepts video files through FFmpeg or raw frames with a declared layout. Decoding restores tightly packed image samples. Keep the original for audio, subtitles, container metadata and the original compressed stream.

The Windows x64 build recognizes 251 FFmpeg pixel layouts. These include 8-bit and 10-bit YUV in 4:2:0, 4:2:2 and 4:4:4, packed RGB and RGBA, and 16-bit grayscale. Decoder availability, geometry and actual storage determine whether a file can be read. For raw video, supply dimensions, layout and frame rate.


On **55 non-8K inputs**, RC7 produced a smaller file than FFV1 Fast-32 every time. It used **5.08% fewer bytes** overall. Across 48 videos it used **12.55% fewer bytes** than lossless x264. Across seven grayscale sequences it used **2.61% fewer bytes** than JPEG XL at effort 9. The [two 8K recordings](8K.md) are reported separately.

## First run

~~~powershell
.\VHENG.exe --compress input.mov capture.vheng
.\VHENG.exe --info capture.vheng
.\VHENG.exe --decompress capture.vheng capture.raw
~~~

**Archive compatibility.** Format 50 alone does not establish compatibility. RC7 checks the stream signature and named pixel format. Keep the matching decoder for older archives and verify restored samples before migrating. Use a fresh destination for each command.

## Results

Use the median elapsed time and median complete archive bytes for each input and codec. Sum these medians over matching inputs before computing ratios. MB and GB are decimal. Timing includes application launch, file I/O and writing raw output. Preparation and SHA-256 verification are outside the timing interval. Shorter times are better.

RC7 and FFV1 Fast-32 each have three new runs. Lossless x264 and JPEG XL each have five stored runs from earlier sessions. The main comparison excludes both 8K recordings. Different layouts of a title count as separate inputs.

|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|6,608.518|183.722|89.823|
|FFV1 Fast-32|6,962.513|46.495|51.315|



## Documentation

- [Operating guide](BEGINNERS-GUIDE.md) · [PDF](BEGINNERS-GUIDE.pdf)
- [Technical manual](TECHNICAL-MANUAL.md) · [PDF](TECHNICAL-MANUAL.pdf)
- [Format and packet specification](FORMAT_CURRENT.md) · [Supported layouts](FORMAT50-UPDATE.md)
- [Benchmarks](BENCHMARKS.md) · [PDF](BENCHMARKS.pdf) · [Median results](evidence/summary.csv)
- [Seven longer 1080p videos](VIDEO-386.html) · [PDF](VIDEO-386.pdf) · [CSV](VIDEO-386.csv)
- [8K supplement](8K.md) · [PDF](8K.pdf) · [Trials](8K-RUNS.csv)
- [Release notes](RELEASE-NOTES.md) · [Project](PROJECT.md) · [Build record](BUILD_RESULT.txt)
- [Evidence guide](evidence/README.md) · [Raw input manifest](evidence/inputs.csv) · [Third-party notices](THIRD_PARTY.txt)
