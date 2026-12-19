# VHENG · Format 50 RC6

**Format 50 RC6 · Windows x64 · User build F4364B7A · 18 December 2026**

Executable SHA-256 `f4364b7adabfed52b9004fc61eae6ee3bc0a6655512bd833e106b642cc0dd6f8`

RC6 updates the lossless decoder. It preserves the Format 50 archive grammar, 48-frame groups, physical-core scheduling, input layouts and command line. The normal Windows executable has developer instrumentation disabled.

## RC6 decoder update

When later groups finish first, the decoder can leave gaps in a temporary file until the earlier groups fill them. After every group has finished writing, VHENG checks the length and clears the sparse flag before publishing the restored file. Volumes that decline sparse allocation use ordinary writes.

In one test on the first 97 frames of 8K Test Video 2, Windows reported 4.89 GB of volume writes, down from 9.50 GB for the same 4.83 GB output. Decode time was essentially unchanged at 61.65 s versus 61.48 s. Both builds produced identical archives and restored the original sample bytes.

## Seven 1080p videos with at least 386 frames

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

![Total archive size and mean encode and decode seconds for the seven 1080p videos](figures/video-386.svg)

RC6 took **5.16% longer to decode than FFV1** on average across the seven videos.

These are all seven videos with at least 386 frames in the main suite. The 398-frame camera recording and six 600-frame UVG clips are 8-bit 4:2:0. The comparison averages three-run medians per input on an Intel Core i9-11900K. FFV1 ran in earlier sessions on the same host. The two 8K recordings have a separate report.

[Seven-video brief](VIDEO-386.pdf) · [Per-file results](VIDEO-386.csv) · [Full comparison](BENCHMARKS.html) · [8K supplement](8K.html)

## Decoder changes

- Store the zero count and total in each four-byte probability entry. The arithmetic coder can use the total directly when splitting its interval.
- Inline the interval decision and use a mask to select the next offset and width.
- Retrieve both diagonal contributions for video luma in one gradient lookup. When a nonzero error has magnitude one, proceed directly to the sign rule. Larger errors continue with the second magnitude decision.

The encoder and decoder use the same counting and rounding rules. All probability entries retain two 16-bit fields. The format adds no flags or packets.

## Release verification

RC6 build A12C2EB0 completed **171 lossless round trips on 57 inputs**. Every decoded length and SHA-256 matched the native source. All three runs of each input produced the same archive length and SHA-256. The installed encoder used 48-frame groups with diagnostics off.

The main comparison covers **48 videos and seven grayscale sequences**. [Test Videos 2 and 3](8K.html) have a separate 8K report. All headline sizes, counts of wins, mean times and throughput figures below exclude them. Each FFV1, x264 and JPEG XL result comes from the frozen comparison records for the same source hash.

## Processing time by length

Each time pair gives **encode / decode seconds per input**. For each input and codec, take the median of three encodes and the median of three decodes separately. Average those medians within a row, giving each input equal weight. The 386-frame boundary is a reporting rule. The codec still starts a group every 48 frames.

| Material | Frames | Files | RC6 (s) | FFV1 (s) | Other | Other (s) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 41 | 3.156 / 3.061 | 1.254 / 1.433 | x264 | 2.029 / 0.861 |
| Video | 386+ | 7 | 11.492 / 9.052 | 9.192 / 8.608 | x264 | 15.084 / 4.561 |
| Grayscale | Under 386 | 2 | 0.246 / 0.214 | 0.120 / 0.123 | JPEG XL 9 | 14.082 / 1.032 |
| Grayscale | 386+ | 5 | 1.447 / 1.247 | 1.408 / 0.895 | JPEG XL 9 | 114.451 / 5.872 |

[Benchmark report](BENCHMARKS.html) · [8K results](8K.html) · [Individual trials](evidence/runs.csv) · [Timing groups](evidence/timings.csv)

The initial two-clip [release checks](verification/round-trips.csv) and [13 cross-build cases](verification/compatibility.csv) remain separate from this suite. The latter include 4:2:2, ten-bit padding, narrow and broad grayscale ranges, four-component storage and partial groups.

## Compatibility and evidence

The reader and writer use Format 50 with five storage signatures. Compatibility checks cover the listed files. Earlier experimental builds also used version 50. Retain the original reader when working with those archives.

## Installation

Extract the Windows x64 package and keep the four DLLs beside `VHENG.exe`. Run the [known-input check](README.md) before using your own material. For a source build, use the supplied `Build.ps1` and the bundled FFmpeg development files. Keep source media for audio, other tracks and container metadata.
