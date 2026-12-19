# VHENG · Engineering summary

**Format 50 RC6 · Windows x64 · User build F4364B7A · 18 December 2026**

Executable SHA-256 `f4364b7adabfed52b9004fc61eae6ee3bc0a6655512bd833e106b642cc0dd6f8`

VHENG is a lossless codec for decoded video samples and grayscale sequences. It writes a `.vheng` archive and restores the samples as tightly packed raw frames. The program selects an input layout once, encodes groups of up to 48 frames independently and writes them in order.

Keep the original media for audio, subtitles, other tracks, rotation information and the original container. Compare a raw source directly with the restored file. For a container, compare with the active samples from the same source decoder.

## Seven 1080p videos with at least 386 frames

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

![Total archive size and mean encode and decode seconds for the seven 1080p videos](figures/video-386.svg)

RC6 took **5.16% longer to decode than FFV1** on average across the seven videos.

These are all seven videos with at least 386 frames in the main suite. The 398-frame camera recording and six 600-frame UVG clips are 8-bit 4:2:0. The comparison averages three-run medians per input on an Intel Core i9-11900K. FFV1 ran in earlier sessions on the same host. The two 8K recordings have a separate report.

[Seven-video brief](VIDEO-386.pdf) · [Per-file results](VIDEO-386.csv) · [Full comparison](BENCHMARKS.html) · [8K supplement](8K.html)

## Development and validation

The project used AI-assisted implementation and analysis. Human decisions set the reconstruction target, acceptable processing cost, test inputs and adoption criteria. A change to prediction affects the error sequence. A change to entropy coding can reduce the cost of the same errors. The development process examined those mechanisms separately and used whole archives to measure their combined effect.

Format 50 uses causal spatial prediction and optional previous-frame tiles. Earlier experiments with general rectangle discovery, long-range reference searches and adaptive cuts are outside this encoder. The adopted design keeps independent groups of 48, a final partial group, previous-frame references within each group and a reversible table option for grayscale data.

Changes to storage mapping or instruction syntax require a matching reader and a verified native round trip. Performance-only changes also use byte comparisons to detect a changed choice or coding history. SIMD development compared interior tiles and boundary cases with the portable implementation. Regression tests include malformed input and the 49-frame demonstration. Timing runs use the installed application.

The reader verifies group bounds and packet consumption. An archive can still change into another legal archive. Retain a trusted digest of the native sequence if long-term verification is required. The application stores active image samples. Medical reconstruction in these tests does not validate clinical metadata, anonymization or diagnostic suitability.

## RC6 verification

RC6 build A12C2EB0 completed **171 lossless round trips on 57 inputs**. Every decoded length and SHA-256 matched the native source. All three runs of each input produced the same archive length and SHA-256. The installed encoder used 48-frame groups with diagnostics off.

The main comparison covers **48 videos and seven grayscale sequences**. [Test Videos 2 and 3](8K.html) have a separate 8K report. All headline sizes, counts of wins, mean times and throughput figures below exclude them. Each FFV1, x264 and JPEG XL result comes from the frozen comparison records for the same source hash.

## Archive size

| Inputs | Reference | RC6 smaller | RC6 bytes | Reference bytes | Saved |
| --- | --- | ---: | ---: | ---: | ---: |
| All 55 | FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| Video | FFV1 | 48/48 | 6,309,073,551 | 6,572,332,326 | 4.01% |
| Video | x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| Grayscale | FFV1 | 7/7 | 302,154,315 | 344,283,305 | 12.24% |
| Grayscale | JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |

Each input contributes one complete archive per codec. Savings divide the total bytes saved by the corresponding reference total. The video and grayscale rows partition the first row. The x264 rows cover video, and JPEG XL effort 9 covers grayscale. JPEG XL was smaller on CT colonography and the 448-slice brain MRI.

## Video and grayscale timings

Each time pair gives **encode / decode seconds per input**. For each input and codec, take the median of three encodes and the median of three decodes separately. Average those medians within a row, giving each input equal weight. The 386-frame boundary is a reporting rule. The codec still starts a group every 48 frames.

| Material | Frames | Files | RC6 (s) | FFV1 (s) | Other | Other (s) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 41 | 3.156 / 3.061 | 1.254 / 1.433 | x264 | 2.029 / 0.861 |
| Video | 386+ | 7 | 11.492 / 9.052 | 9.192 / 8.608 | x264 | 15.084 / 4.561 |
| Grayscale | Under 386 | 2 | 0.246 / 0.214 | 0.120 / 0.123 | JPEG XL 9 | 14.082 / 1.032 |
| Grayscale | 386+ | 5 | 1.447 / 1.247 | 1.408 / 0.895 | JPEG XL 9 | 114.451 / 5.872 |

On the seven longer videos, RC6 averaged 9.052 seconds to decode, compared with 8.608 for FFV1 and 4.561 for x264. RC6 encoded these files in less time than x264 on average. On the 41 shorter videos, both reference codecs were faster in both directions. All nine 10-bit videos are in this shorter set.

The shorter and longer sets differ in content, resolution and layout. A 96-frame file offers two independent groups. Test Video 1 offers nine and each UVG input offers thirteen. These results describe complete processes on one eight-core machine. They cannot isolate the effect of concurrency or a single decoder optimization.

[Benchmark report](BENCHMARKS.html) · [8K results](8K.html) · [Individual trials](evidence/runs.csv) · [Timing groups](evidence/timings.csv)
