# VHENG · Documentation index

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

VHENG compresses decoded video samples and grayscale sequences losslessly. It accepts video files through FFmpeg or raw frames with a declared layout. Decoding restores tightly packed image samples. Keep the original for audio, subtitles, container metadata and the original compressed stream.

- [Operating guide](BEGINNERS-GUIDE.md) · [PDF](BEGINNERS-GUIDE.pdf)
- [Technical manual](TECHNICAL-MANUAL.md) · [PDF](TECHNICAL-MANUAL.pdf)
- [Format and packet specification](FORMAT_CURRENT.md) · [Supported layouts](FORMAT50-UPDATE.md)
- [Benchmarks](BENCHMARKS.md) · [PDF](BENCHMARKS.pdf) · [Median results](evidence/summary.csv)
- [Seven longer 1080p videos](VIDEO-386.html) · [PDF](VIDEO-386.pdf) · [CSV](VIDEO-386.csv)
- [8K supplement](8K.md) · [PDF](8K.pdf) · [Trials](8K-RUNS.csv)
- [Release notes](RELEASE-NOTES.md) · [Project](PROJECT.md) · [Build record](BUILD_RESULT.txt)
- [Evidence guide](evidence/README.md) · [Raw input manifest](evidence/inputs.csv) · [Third-party notices](THIRD_PARTY.txt)

**Archive compatibility.** Format 50 alone does not establish compatibility. RC7 checks the stream signature and named pixel format. Keep the matching decoder for older archives and verify restored samples before migrating. Use a fresh destination for each command.
