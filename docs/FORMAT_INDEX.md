# Format documentation

[Operating guide](BEGINNERS-GUIDE.md) · [Benchmarks](BENCHMARKS.md) · [8K results](8K.md) · [Technical manual](TECHNICAL-MANUAL.md) · [Archive format](FORMAT_CURRENT.md) · [Layout inventory](FORMAT80-UPDATE.md) · [Release notes](RELEASE-NOTES.md)

**Compatibility.** Use Windows x64 with AVX2, BMI2 and POPCNT for this build. Keep the matching reader for every previous archive, including [Format 50 RC7](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc7). RC8 writes and reads Format 80. To migrate, restore with the original reader, confirm the layout, encode a new archive and compare the two raw outputs before retiring anything.
