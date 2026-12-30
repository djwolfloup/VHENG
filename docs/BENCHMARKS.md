# Benchmark report

## 55 non-8K inputs

Across 55 non-8K inputs, summed median decode time fell from **89.82 s in RC7 to 42.04 s in RC8**. Archives grew 1.53% against RC7. Against FFV1 Fast-32, RC8 used 3.64% fewer bytes and 18.07% less decode time. Encoding took 2.51 times as long as FFV1. These measurements describe one Windows system.

| Codec | MB | Encode s | Decode s | Decode CPU s |
|---|---:|---:|---:|---:|
| VHENG RC8 | 6,709.311 | 116.730 | 42.043 | 366.422 |
| VHENG RC7 | 6,608.518 | 183.722 | 89.823 | 857.938 |
| FFV1 Fast-32 | 6,962.513 | 46.495 | 51.315 | 679.250 |

RC8 beat FFV1 on archive size for 53 inputs, on decode time for 51 and on both for 49. FFV1 compressed BicycleDriving420 and YachtRide more tightly. It decoded Bear, MeridianShore, Freiburg and MR-Breast sooner. RC8 consumed fewer decoding CPU seconds on all 55.

## 48 colour inputs

| Codec | MB | Encode s | Decode s | Decode CPU s |
|---|---:|---:|---:|---:|
| VHENG RC8 | 6,404.871 | 112.508 | 40.164 | 349.625 |
| VHENG RC7 | 6,306.064 | 177.962 | 85.999 | 820.984 |
| FFV1 Fast-32 | 6,611.190 | 44.489 | 49.117 | 651.703 |
| x264 ultrafast | 8,704.286 | 20.018 | 22.165 | 213.719 |
| x264 placebo | 7,153.752 | 1,549.150 | 112.720 | 552.906 |

Relative to lossless x264 Ultrafast, RC8 used 26.42% fewer bytes and 81.20% more decode time. Compared with x264 Placebo, RC8 used 10.47% fewer bytes and 64.37% less decode time. [Longer sequences](VIDEO-386.md) and [8K results](8K.md) are reported separately.

## Seven grayscale inputs

| Codec | MB | Encode s | Decode s | Decode CPU s |
|---|---:|---:|---:|---:|
| VHENG RC8 | 304.441 | 4.221 | 1.879 | 16.797 |
| VHENG RC7 | 302.454 | 5.760 | 3.824 | 36.953 |
| FFV1 Fast-32 | 351.323 | 2.007 | 2.198 | 27.547 |
| JPEG XL 9 | 310.550 | 599.480 | 31.510 | — |

RC8 used 1.97% fewer bytes than JPEG XL in aggregate and produced smaller archives on four of seven inputs.

## How to read these results

Windows 11, Intel Core i9-11900K, eight physical cores and sixteen logical processors. Each codec was timed in a separate process including output. Preparation and verification were outside the timer. The tables sum per-input medians for each metric. MB means 1,000,000 bytes. CPU seconds accumulate across threads. No electrical energy was measured.

RC8 ran five times per non-8K input and three times per 8K input. All 281 restores matched the native input SHA-256 and each input produced one archive digest. Results include slow trials. The 55 non-8K inputs cover 48 colour and seven grayscale sequences. Different layouts count separately.

Historical RC7 and FFV1 measurements use three runs each. Non-8K x264 and JPEG XL measurements use five each. Hardware, storage state and competing activity can influence comparisons across sessions. These are project measurements on a known development corpus. They do not establish performance on unseen material.

FFV1 Fast-32 is the project's name for FFV1 level 3 with 32 slices, context 1, range_tab, GOP 48 and slice CRC disabled. Decoding used automatic threading except for 16 threads at 8K. Lossless libx264 used QP 0, GOP 48 and scene cut disabled. Both use Matroska. JPEG XL used effort 9 and a stored ZIP of frames. Missing resource counters are blank.

[Per-title medians](evidence/summary.csv) · [All trials](evidence/runs.csv) · [Source inventory](evidence/inputs.csv) · [Verification](evidence/README.md)
