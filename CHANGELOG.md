# VHENG release notes

## Format 50 RC6 · 18 December 2026

[Release and downloads](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc6) · [Release notes](docs/RELEASE-NOTES.md) · [Benchmark report](docs/BENCHMARKS.md)

**Windows x64 pre-release · Updated build F4364B7A.** When later groups finish first, the decoder can leave gaps in a temporary file until the earlier groups fill them. After every group has finished writing, VHENG checks the length and clears the sparse flag before publishing the restored file. Volumes that decline sparse allocation use ordinary writes.

In one test on the first 97 frames of 8K Test Video 2, Windows reported 4.89 GB of volume writes, down from 9.50 GB for the same 4.83 GB output. Decode time was essentially unchanged at 61.65 s versus 61.48 s. Both builds produced identical archives and restored the original sample bytes.

**Original build A12C2EB0.** RC6 updates the decoder while keeping the archive syntax, group size, input layouts and command line unchanged.

- Store the zero count and total in each four-byte probability entry and use the total directly in the arithmetic decoder.
- Combine the two diagonal gradient lookups for luma. Decode the sign directly for errors of magnitude one.
- Verify 171 exact round trips on 57 inputs. Report the two 8K inputs separately and group processing times by input length.
- Include the full comparison records, updated manuals and a seven-video report for the longer 1080p sequences.

## Format 50 RC5 · 18 December 2026

[Release and downloads](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc5) · [Operating guide](https://djwolfloup.github.io/VHENG/BEGINNERS-GUIDE.html) · [Benchmark report](https://djwolfloup.github.io/VHENG/BENCHMARKS.html)

**Windows x64 pre-release · User build F829E00B.** This release expands the accepted pixel layouts, updates 16-bit grayscale prediction and adds runtime CPU dispatch. The 48-frame group structure stays in place.

### Codec and application

- Added 8-bit and 10-bit 4:2:2 processing, including packed layouts. The input reader determines the pixel layout up front. The implementation now covers five storage signatures, including integer words and storage rows for formats without independently addressable components.
- Extended grayscale palette selection to compare spatial and same-position temporal index prediction against native coding, including the table cost.
- Added portable, AVX2 and AVX-512 implementations for selected operations. The [dispatch table](https://djwolfloup.github.io/VHENG/FORMAT50-UPDATE.html) gives the operations, hardware requirements and fallbacks.
- Simplified progress reporting and separated developer instrumentation from the user executable. Input, stream and allocation validation remain enabled.

### Documentation and measurements

The [55-input report](https://djwolfloup.github.io/VHENG/BENCHMARKS.html) includes 4:2:2 inputs, six 600-frame UVG clips, seven grayscale sequences, and three timed runs per codec and input. All 495 decoded byte counts and hashes matched their raw sources. The earlier 49 inputs retain their reference measurements. The six UVG titles add 54 runs.

The report compares complete archives, records the two grayscale cases where JPEG XL compressed further, and gives encode and decode times for each input. [Trial records and verification instructions](https://github.com/djwolfloup/VHENG/tree/format50-rc5/docs/evidence) accompany the online and offline manuals.

### Compatibility

Use the reader distributed with the archive's build. Format version 50 alone does not guarantee compatibility across development revisions. Keep original media for non-image tracks, acquisition metadata and container information. This pre-release has no independent archival or clinical certification.

## Format 50 RC4 · 17 December 2026

[Previous release](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc4) · [Source and documentation at RC4](https://github.com/djwolfloup/VHENG/tree/format50-rc4)

The first public review package included planar video, 10-bit 4:2:0 and 16-bit grayscale coding, manuals and a 35-input comparison.
