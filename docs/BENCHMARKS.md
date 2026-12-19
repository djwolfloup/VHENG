# VHENG · Benchmark record

**Format 50 RC6 · Windows x64 · User build A12C2EB0 · 18 December 2026**

Executable SHA-256 `a12c2eb04c3a7c8a688c152882bd8e1fa9599929c46cc88c0219460f448c36c9`

The RC6 user build completed **171 lossless round trips on 57 inputs**. Every decoded length and SHA-256 matched the native source. All three runs of each input produced the same archive length and SHA-256. The installed encoder used 48-frame groups with diagnostics off.

The main comparison covers **48 videos and seven grayscale sequences**. [Test Videos 2 and 3](8K.html) have a separate 8K report. All headline sizes, counts of wins, mean times and throughput figures below exclude them. Each FFV1, x264 and JPEG XL result comes from the frozen comparison records for the same source hash.

**Seven 1080p videos with at least 386 frames** · [Compare files](#seven-longer-1080p-videos) · [One-page PDF](VIDEO-386.pdf)

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

![Total archive size and mean encode and decode seconds for the seven 1080p videos](figures/video-386.svg)

## Contents

- [1. Size by collection](#1-size-by-collection)
- [2. Processing time](#2-processing-time)
- [3. Per-file outcomes](#3-per-file-outcomes)
- [4. At least 386 frames](#4-at-least-386-frames)
- [5. Fewer than 386 frames](#5-fewer-than-386-frames)
- [6. UVG archive structure](#6-uvg-archive-structure)
- [7. Benchmark protocol](#7-benchmark-protocol)
- [8. Reproduction](#8-reproduction)

**Full suite.** RC6 saved 305,387,765 bytes against FFV1 across all 55 inputs. The 48 videos accounted for 263,258,775 of those bytes. The other 42,128,990 came from seven grayscale sequences.

[Benchmark report](BENCHMARKS.html) · [8K results](8K.html) · [Individual trials](evidence/runs.csv) · [Timing groups](evidence/timings.csv)

## 1. Size by collection

### Seven longer 1080p videos

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

| Codec | Total bytes | Encode per file | Decode per file | Decode fps |
| --- | ---: | ---: | ---: | ---: |
| VHENG RC6 | 3,849,205,570 | 11.492 s | 9.052 s | 63.1 |
| FFV1 | 3,910,542,759 | 9.192 s | 8.608 s | 66.3 |
| x264 lossless | 4,167,296,829 | 15.084 s | 4.561 s | 125.2 |

RC6 took **5.16% longer to decode than FFV1** on average across the seven videos.

#### Per-file results

RC6 size in decimal MB, percentage saved against each reference and median decode seconds for each codec.

| Video | Frames | RC6 MB | vs FFV1 | vs x264 | RC6 (s) | FFV1 (s) | x264 (s) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Test Video 1 | 398 | 197.78 | 7.22% | 6.15% | 4.570 | 6.239 | 1.508 |
| Beauty | 600 | 784.52 | 0.81% | 6.38% | 11.167 | 10.876 | 4.656 |
| Bosphorus | 600 | 500.11 | 1.80% | 8.31% | 8.876 | 7.692 | 5.827 |
| HoneyBee | 600 | 660.20 | 1.69% | 6.24% | 10.315 | 9.293 | 3.972 |
| Jockey | 600 | 606.15 | 0.34% | 8.43% | 9.722 | 8.817 | 3.625 |
| ReadySteadyGo | 600 | 557.95 | 2.56% | 5.43% | 9.524 | 8.968 | 5.989 |
| YachtRide | 600 | 542.49 | 0.42% | 12.09% | 9.192 | 8.374 | 6.350 |

With a 48-frame group limit, Test Video 1 has nine groups and each UVG input has thirteen. Either can supply work to all eight physical cores. A 96-frame clip supplies two groups. The 386-frame cutoff only sorts the results.

These are all seven videos with at least 386 frames in the main suite. The 398-frame camera recording and six 600-frame UVG clips are 8-bit 4:2:0. The comparison averages three-run medians per input on an Intel Core i9-11900K. FFV1 ran in earlier sessions on the same host. The two 8K recordings have a separate report.

[Seven-video brief](VIDEO-386.pdf) · [Per-file results](VIDEO-386.csv) · [Full comparison](BENCHMARKS.html) · [8K supplement](8K.html)

### All 55 main inputs

| Inputs | Reference | RC6 smaller | RC6 bytes | Reference bytes | Saved |
| --- | --- | ---: | ---: | ---: | ---: |
| All 55 | FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| Video | FFV1 | 48/48 | 6,309,073,551 | 6,572,332,326 | 4.01% |
| Video | x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| Grayscale | FFV1 | 7/7 | 302,154,315 | 344,283,305 | 12.24% |
| Grayscale | JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |

Each input contributes one complete archive per codec. Savings divide the total bytes saved by the corresponding reference total. The video and grayscale rows partition the first row. The x264 rows cover video, and JPEG XL effort 9 covers grayscale. JPEG XL was smaller on CT colonography and the 448-slice brain MRI.

### Complete files by source and layout

| Collection | Files | RC6 bytes | vs FFV1 | Other | vs other |
| --- | ---: | ---: | ---: | ---: | ---: |
| 8-bit 4:2:0 | 11 | 779,377,770 | 6.15% | x264 | 13.57% |
| 8-bit 4:2:2 | 10 | 613,752,223 | 6.80% | x264 | 20.04% |
| 8-bit 4:2:2 pilot | 2 | 135,116,885 | 7.61% | x264 | 18.37% |
| 8-bit 4:4:4 | 10 | 633,690,648 | 9.16% | x264 | 28.80% |
| UVG 1080p | 6 | 3,651,429,522 | 1.24% | x264 | 7.71% |
| 10-bit 4:2:0 | 7 | 323,808,474 | 8.67% | x264 | 4.75% |
| 10-bit 4:2:2 | 2 | 171,898,029 | 8.36% | x264 | 9.38% |
| 16-bit grayscale | 7 | 302,154,315 | 12.24% | JPEG XL 9 | 2.70% |

The 8-bit 4:2:0 row combines ten USTC videos and Test Video 1. The six UVG files have a separate row. The 4:2:2 pilot inputs use a different conversion filter from the other 4:2:2 files. Each row compares matching input digests. For example, the 8-bit 4:4:4 row saved 63,923,537 bytes against FFV1.

## 2. Processing time

Each time pair gives **encode / decode seconds per input**. For each input and codec, take the median of three encodes and the median of three decodes separately. Average those medians within a row, giving each input equal weight. The 386-frame boundary is a reporting rule. The codec still starts a group every 48 frames.

| Material | Frames | Files | RC6 (s) | FFV1 (s) | Other | Other (s) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 41 | 3.156 / 3.061 | 1.254 / 1.433 | x264 | 2.029 / 0.861 |
| Video | 386+ | 7 | 11.492 / 9.052 | 9.192 / 8.608 | x264 | 15.084 / 4.561 |
| Grayscale | Under 386 | 2 | 0.246 / 0.214 | 0.120 / 0.123 | JPEG XL 9 | 14.082 / 1.032 |
| Grayscale | 386+ | 5 | 1.447 / 1.247 | 1.408 / 0.895 | JPEG XL 9 | 114.451 / 5.872 |


![Mean encode and decode seconds by sequence length and material](figures/timing-bands.svg)

On the seven longer videos, RC6 averaged 9.052 seconds to decode, compared with 8.608 for FFV1 and 4.561 for x264. RC6 encoded these files in less time than x264 on average. On the 41 shorter videos, both reference codecs were faster in both directions. All nine 10-bit videos are in this shorter set.

### Throughput

Frames per second, **encode / decode**, calculated as total frames divided by the sum of per-input median seconds in that row. One grayscale slice counts as one frame.

| Material | Length | Frames | RC6 | FFV1 | Other | Other rate |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 3,967 | 30.66 / 31.61 | 77.18 / 67.51 | x264 | 47.68 / 112.39 |
| Video | 386+ | 3,998 | 49.70 / 63.09 | 62.14 / 66.35 | x264 | 37.86 / 125.23 |
| Grayscale | Under 386 | 222 | 450.82 / 519.47 | 927.98 / 900.97 | JPEG XL 9 | 7.88 / 107.61 |
| Grayscale | 386+ | 2,358 | 325.91 / 378.29 | 334.87 / 526.73 | JPEG XL 9 | 4.12 / 80.31 |

## 3. Per-file outcomes

Each count shows how many times RC6 produced a smaller archive, finished encoding sooner or finished decoding sooner than the named codec. Each input contributes one comparison per reference. Smaller files and shorter times are counted independently. The two 8K files appear only in the supplement.

| Material | Frames | Reference | Files | Smaller | Faster encode | Faster decode |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Video | 386+ | FFV1 | 7 | 7 | 0 | 1 |
| Video | 386+ | x264 | 7 | 7 | 6 | 0 |
| Grayscale | 386+ | FFV1 | 5 | 5 | 1 | 0 |
| Grayscale | 386+ | JPEG XL 9 | 5 | 3 | 5 | 5 |
| Video | Under 386 | FFV1 | 41 | 41 | 1 | 1 |
| Video | Under 386 | x264 | 41 | 41 | 2 | 1 |
| Grayscale | Under 386 | FFV1 | 2 | 2 | 0 | 0 |
| Grayscale | Under 386 | JPEG XL 9 | 2 | 2 | 2 | 2 |

### Seven longer videos

The camera recording and six UVG clips each contain at least 386 frames. The table reports decimal MB. Each column lists complete files, including container and signaling bytes.

| Input | Frames | RC6 MB | FFV1 MB | x264 MB |
| --- | ---: | ---: | ---: | ---: |
| Test Video 1 | 398 | 197.776 | 213.170 | 210.736 |
| Beauty | 600 | 784.525 | 790.913 | 837.947 |
| Bosphorus | 600 | 500.113 | 509.298 | 545.457 |
| HoneyBee | 600 | 660.200 | 671.532 | 704.156 |
| Jockey | 600 | 606.149 | 608.235 | 661.933 |
| ReadySteadyGo | 600 | 557.953 | 572.633 | 589.998 |
| YachtRide | 600 | 542.490 | 544.762 | 617.070 |

The [per-file CSV](VIDEO-386.csv) includes the three median encode and decode times per title and the recorded hashes. The [matched timing table](evidence/timings.csv) gives counts, seconds and frame rates for each material and length group.

### Scope

The 386-frame reporting threshold leaves a 398-frame camera recording and six 600-frame sequences in the longer video set. All seven are 8-bit 4:2:0. The grayscale and shorter video collections differ in resolution, content and storage layout. Performance on the featured inputs cannot establish throughput for other workloads.

## 4. At least 386 frames

Complete archive bytes and elapsed seconds. Encode and decode are independent medians of three trials. All three methods reconstructed identical samples on each input. The labels match the input identifiers in the CSV files.

### UVG 1080p · 120 fps

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| Beauty | 600 | RC6 | 784,524,735 | 12.672 | 11.167 |
| Beauty | 600 | FFV1 | 790,912,768 | 10.893 | 10.876 |
| Beauty | 600 | x264 | 837,947,412 | 21.312 | 4.656 |
| Bosphorus | 600 | RC6 | 500,112,630 | 12.659 | 8.876 |
| Bosphorus | 600 | FFV1 | 509,297,986 | 9.974 | 7.692 |
| Bosphorus | 600 | x264 | 545,456,922 | 14.183 | 5.827 |
| HoneyBee | 600 | RC6 | 660,200,268 | 12.586 | 10.315 |
| HoneyBee | 600 | FFV1 | 671,531,929 | 9.056 | 9.293 |
| HoneyBee | 600 | x264 | 704,155,980 | 16.985 | 3.972 |
| Jockey | 600 | RC6 | 606,149,462 | 11.278 | 9.722 |
| Jockey | 600 | FFV1 | 608,234,769 | 8.396 | 8.817 |
| Jockey | 600 | x264 | 661,933,373 | 17.992 | 3.625 |
| ReadySteadyGo | 600 | RC6 | 557,952,748 | 12.661 | 9.524 |
| ReadySteadyGo | 600 | FFV1 | 572,632,864 | 11.189 | 8.968 |
| ReadySteadyGo | 600 | x264 | 589,998,047 | 13.420 | 5.989 |
| YachtRide | 600 | RC6 | 542,489,679 | 12.125 | 9.192 |
| YachtRide | 600 | FFV1 | 544,762,468 | 10.670 | 8.374 |
| YachtRide | 600 | x264 | 617,069,504 | 15.311 | 6.350 |

### 8-bit 4:2:0 · Test Video 1

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| TV1 | 398 | RC6 | 197,776,048 | 6.467 | 4.570 |
| TV1 | 398 | FFV1 | 213,169,975 | 4.165 | 6.239 |
| TV1 | 398 | x264 | 210,735,591 | 6.387 | 1.508 |

### 16-bit · Depth and larger volumes

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| Freiburg | 595 | RC6 | 18,438,586 | 0.735 | 0.764 |
| Freiburg | 595 | FFV1 | 39,651,468 | 0.726 | 0.696 |
| Freiburg | 595 | JPEG XL 9 | 18,951,151 | 144.060 | 6.547 |
| CT-Colon | 432 | RC6 | 86,636,623 | 2.135 | 1.710 |
| CT-Colon | 432 | FFV1 | 89,854,273 | 1.102 | 1.137 |
| CT-Colon | 432 | JPEG XL 9 | 85,027,859 | 106.312 | 5.854 |
| CT-Lung | 493 | RC6 | 84,146,672 | 1.816 | 1.595 |
| CT-Lung | 493 | FFV1 | 95,116,686 | 3.810 | 1.193 |
| CT-Lung | 493 | JPEG XL 9 | 91,107,870 | 156.804 | 6.141 |
| MR-Brain | 448 | RC6 | 85,193,476 | 2.113 | 1.726 |
| MR-Brain | 448 | FFV1 | 87,100,530 | 1.050 | 1.095 |
| MR-Brain | 448 | JPEG XL 9 | 84,474,149 | 117.257 | 5.962 |
| MR-Breast | 390 | RC6 | 17,746,137 | 0.437 | 0.438 |
| MR-Breast | 390 | FFV1 | 21,863,298 | 0.354 | 0.356 |
| MR-Breast | 390 | JPEG XL 9 | 20,657,334 | 47.824 | 4.856 |

## 5. Fewer than 386 frames

Complete archive bytes and elapsed seconds. Encode and decode are independent medians of three trials. All three methods reconstructed identical samples on each input. The labels match the input identifiers in the CSV files.

### 8-bit 4:2:0 · USTC, first set

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| Badminton420 | 96 | RC6 | 56,659,821 | 3.350 | 3.255 |
| Badminton420 | 96 | FFV1 | 57,723,786 | 1.069 | 1.316 |
| Badminton420 | 96 | x264 | 67,482,226 | 2.000 | 0.811 |
| BasketballDrill420 | 96 | RC6 | 63,868,494 | 3.587 | 3.308 |
| BasketballDrill420 | 96 | FFV1 | 66,415,377 | 1.231 | 1.520 |
| BasketballDrill420 | 96 | x264 | 75,011,146 | 2.010 | 0.879 |
| BasketballPass420 | 96 | RC6 | 65,355,815 | 3.345 | 3.385 |
| BasketballPass420 | 96 | FFV1 | 66,500,882 | 1.231 | 1.406 |
| BasketballPass420 | 96 | x264 | 75,929,042 | 2.050 | 0.862 |
| BicycleDriving420 | 96 | RC6 | 44,092,338 | 2.729 | 2.951 |
| BicycleDriving420 | 96 | FFV1 | 44,819,920 | 0.922 | 1.029 |
| BicycleDriving420 | 96 | x264 | 59,940,000 | 2.117 | 0.709 |
| Dancing420 | 96 | RC6 | 61,679,832 | 3.585 | 3.327 |
| Dancing420 | 96 | FFV1 | 68,620,764 | 1.212 | 1.471 |
| Dancing420 | 96 | x264 | 72,883,694 | 2.073 | 0.835 |

### 8-bit 4:2:0 · USTC, second set

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| FourPeople420 | 96 | RC6 | 59,537,620 | 3.750 | 3.408 |
| FourPeople420 | 96 | FFV1 | 65,922,106 | 1.162 | 1.397 |
| FourPeople420 | 96 | x264 | 69,781,978 | 2.002 | 0.793 |
| ParkWalking420 | 96 | RC6 | 50,463,145 | 3.053 | 3.083 |
| ParkWalking420 | 96 | FFV1 | 54,694,207 | 1.055 | 1.276 |
| ParkWalking420 | 96 | x264 | 62,571,867 | 1.914 | 0.836 |
| Running420 | 96 | RC6 | 66,675,012 | 3.584 | 3.588 |
| Running420 | 96 | FFV1 | 69,899,900 | 1.185 | 1.457 |
| Running420 | 96 | x264 | 74,829,263 | 1.997 | 0.865 |
| ShakingHands420 | 96 | RC6 | 65,365,507 | 3.559 | 3.737 |
| ShakingHands420 | 96 | FFV1 | 73,427,367 | 1.211 | 1.466 |
| ShakingHands420 | 96 | x264 | 74,872,741 | 1.922 | 0.935 |
| Snooker420 | 96 | RC6 | 47,904,138 | 3.414 | 3.200 |
| Snooker420 | 96 | FFV1 | 49,284,020 | 0.982 | 1.191 |
| Snooker420 | 96 | x264 | 57,721,203 | 1.880 | 0.765 |

### 8-bit 4:2:2 · USTC, first set

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| Badminton422 | 96 | RC6 | 58,613,529 | 3.284 | 3.295 |
| Badminton422 | 96 | FFV1 | 60,721,261 | 1.222 | 1.441 |
| Badminton422 | 96 | x264 | 73,884,343 | 2.131 | 0.823 |
| BasketballDrill422 | 96 | RC6 | 67,689,279 | 3.554 | 3.356 |
| BasketballDrill422 | 96 | FFV1 | 71,272,064 | 1.404 | 1.704 |
| BasketballDrill422 | 96 | x264 | 87,165,296 | 2.208 | 0.944 |
| BasketballPass422 | 96 | RC6 | 68,057,921 | 3.398 | 3.415 |
| BasketballPass422 | 96 | FFV1 | 70,482,335 | 1.313 | 1.573 |
| BasketballPass422 | 96 | x264 | 84,903,009 | 2.211 | 0.905 |
| BicycleDriving422 | 96 | RC6 | 47,090,830 | 2.777 | 3.070 |
| BicycleDriving422 | 96 | FFV1 | 48,933,767 | 1.034 | 1.256 |
| BicycleDriving422 | 96 | x264 | 66,795,074 | 2.322 | 0.799 |
| Dancing422 | 96 | RC6 | 68,188,700 | 3.631 | 3.359 |
| Dancing422 | 96 | FFV1 | 75,931,068 | 1.461 | 1.845 |
| Dancing422 | 96 | x264 | 83,079,951 | 2.336 | 0.907 |

### 8-bit 4:2:2 · USTC, second set

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| FourPeople422 | 96 | RC6 | 62,649,775 | 3.849 | 3.466 |
| FourPeople422 | 96 | FFV1 | 69,354,236 | 1.332 | 1.594 |
| FourPeople422 | 96 | x264 | 76,472,679 | 2.205 | 0.874 |
| ParkWalking422 | 96 | RC6 | 54,219,009 | 2.902 | 3.104 |
| ParkWalking422 | 96 | FFV1 | 59,447,776 | 1.245 | 1.435 |
| ParkWalking422 | 96 | x264 | 70,677,804 | 2.210 | 0.855 |
| Running422 | 96 | RC6 | 70,488,835 | 3.691 | 3.666 |
| Running422 | 96 | FFV1 | 74,531,168 | 1.367 | 1.635 |
| Running422 | 96 | x264 | 82,535,933 | 2.187 | 0.905 |
| ShakingHands422 | 96 | RC6 | 67,576,857 | 3.736 | 3.760 |
| ShakingHands422 | 96 | FFV1 | 76,358,649 | 1.409 | 1.667 |
| ShakingHands422 | 96 | x264 | 80,867,238 | 2.145 | 0.993 |
| Snooker422 | 96 | RC6 | 49,177,488 | 3.221 | 3.203 |
| Snooker422 | 96 | FFV1 | 51,467,503 | 1.136 | 1.348 |
| Snooker422 | 96 | x264 | 61,239,498 | 2.066 | 0.784 |

### 4:2:2 · Separate conversion tests

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| BasketballPass422pilot | 96 | RC6 | 67,695,596 | 3.484 | 3.435 |
| BasketballPass422pilot | 96 | FFV1 | 70,063,301 | 1.316 | 1.575 |
| BasketballPass422pilot | 96 | x264 | 84,736,023 | 2.293 | 0.918 |
| ShakingHands422pilot | 96 | RC6 | 67,421,289 | 3.468 | 3.787 |
| ShakingHands422pilot | 96 | FFV1 | 76,175,345 | 1.376 | 1.623 |
| ShakingHands422pilot | 96 | x264 | 80,781,641 | 2.176 | 0.997 |
| DrivingPOV422 | 96 | RC6 | 91,995,312 | 2.898 | 2.542 |
| DrivingPOV422 | 96 | FFV1 | 101,744,924 | 1.295 | 1.517 |
| DrivingPOV422 | 96 | x264 | 102,026,540 | 1.750 | 1.139 |
| RollerCoaster422 | 96 | RC6 | 79,902,717 | 2.518 | 2.279 |
| RollerCoaster422 | 96 | FFV1 | 85,838,124 | 1.188 | 1.415 |
| RollerCoaster422 | 96 | x264 | 87,660,629 | 1.665 | 0.984 |

### 8-bit 4:4:4 · USTC, first set

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| Badminton444 | 96 | RC6 | 59,400,849 | 3.649 | 3.355 |
| Badminton444 | 96 | FFV1 | 63,470,971 | 1.480 | 1.682 |
| Badminton444 | 96 | x264 | 83,061,352 | 2.533 | 0.964 |
| BasketballDrill444 | 96 | RC6 | 70,453,740 | 3.545 | 3.439 |
| BasketballDrill444 | 96 | FFV1 | 76,105,680 | 1.687 | 2.001 |
| BasketballDrill444 | 96 | x264 | 101,966,406 | 2.646 | 1.113 |
| BasketballPass444 | 96 | RC6 | 69,878,746 | 3.568 | 3.550 |
| BasketballPass444 | 96 | FFV1 | 74,447,416 | 1.582 | 1.873 |
| BasketballPass444 | 96 | x264 | 98,675,857 | 2.893 | 1.043 |
| BicycleDriving444 | 96 | RC6 | 47,681,947 | 3.181 | 3.129 |
| BicycleDriving444 | 96 | FFV1 | 51,221,292 | 1.260 | 1.520 |
| BicycleDriving444 | 96 | x264 | 76,472,162 | 2.513 | 0.899 |
| Dancing444 | 96 | RC6 | 73,707,773 | 3.801 | 3.453 |
| Dancing444 | 96 | FFV1 | 83,515,646 | 1.747 | 2.070 |
| Dancing444 | 96 | x264 | 100,509,787 | 2.656 | 1.021 |

### 8-bit 4:4:4 · USTC, second set

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| FourPeople444 | 96 | RC6 | 64,471,443 | 3.927 | 3.559 |
| FourPeople444 | 96 | FFV1 | 72,996,213 | 1.574 | 1.847 |
| FourPeople444 | 96 | x264 | 87,935,409 | 2.536 | 1.024 |
| ParkWalking444 | 96 | RC6 | 56,746,258 | 3.010 | 3.165 |
| ParkWalking444 | 96 | FFV1 | 63,856,975 | 1.442 | 1.695 |
| ParkWalking444 | 96 | x264 | 84,151,072 | 2.608 | 1.028 |
| Running444 | 96 | RC6 | 73,198,744 | 3.783 | 3.725 |
| Running444 | 96 | FFV1 | 79,226,263 | 1.605 | 1.895 |
| Running444 | 96 | x264 | 96,702,641 | 2.700 | 1.011 |
| ShakingHands444 | 96 | RC6 | 68,545,388 | 3.785 | 3.801 |
| ShakingHands444 | 96 | FFV1 | 78,932,321 | 1.595 | 1.864 |
| ShakingHands444 | 96 | x264 | 93,412,788 | 2.668 | 1.115 |
| Snooker444 | 96 | RC6 | 49,605,760 | 3.575 | 3.256 |
| Snooker444 | 96 | FFV1 | 53,841,408 | 1.310 | 1.546 |
| Snooker444 | 96 | x264 | 67,165,771 | 2.364 | 0.904 |

### 10-bit 4:2:0 · Video

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| Bear | 82 | RC6 | 31,290,949 | 1.980 | 1.653 |
| Bear | 82 | FFV1 | 39,182,268 | 0.545 | 0.664 |
| Bear | 82 | x264 | 38,383,524 | 1.042 | 0.503 |
| DrivingPOV | 130 | RC6 | 111,533,007 | 3.018 | 2.583 |
| DrivingPOV | 130 | FFV1 | 120,829,475 | 1.441 | 1.617 |
| DrivingPOV | 130 | x264 | 111,671,296 | 1.764 | 1.157 |
| MeridianShore | 49 | RC6 | 78,411,312 | 5.041 | 5.110 |
| MeridianShore | 49 | FFV1 | 81,648,200 | 3.097 | 1.475 |
| MeridianShore | 49 | x264 | 84,527,896 | 1.871 | 1.052 |
| RollerCoaster | 130 | RC6 | 95,941,795 | 2.620 | 2.301 |
| RollerCoaster | 130 | FFV1 | 100,296,864 | 1.347 | 1.508 |
| RollerCoaster | 130 | x264 | 97,207,582 | 1.803 | 1.028 |

### 10-bit 4:2:0 · Conformance clips

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| DBLK | 8 | RC6 | 178,280 | 0.045 | 0.038 |
| DBLK | 8 | FFV1 | 217,213 | 0.053 | 0.056 |
| DBLK | 8 | x264 | 178,750 | 0.057 | 0.065 |
| WP | 256 | RC6 | 4,800,946 | 0.291 | 0.205 |
| WP | 256 | FFV1 | 9,209,173 | 0.184 | 0.188 |
| WP | 256 | x264 | 6,007,451 | 0.545 | 0.140 |
| WPP | 48 | RC6 | 1,652,185 | 0.208 | 0.187 |
| WPP | 48 | FFV1 | 3,162,339 | 0.093 | 0.108 |
| WPP | 48 | x264 | 1,980,029 | 0.139 | 0.111 |

### 16-bit · Stanford CT and MRI

| Input | Frames | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | --- | ---: | ---: | ---: |
| CThead | 113 | RC6 | 4,185,552 | 0.236 | 0.195 |
| CThead | 113 | FFV1 | 4,610,425 | 0.109 | 0.112 |
| CThead | 113 | JPEG XL 9 | 4,283,929 | 12.405 | 1.046 |
| MRbrain | 109 | RC6 | 5,807,269 | 0.256 | 0.232 |
| MRbrain | 109 | FFV1 | 6,086,625 | 0.130 | 0.134 |
| MRbrain | 109 | JPEG XL 9 | 6,047,914 | 15.759 | 1.017 |

## 6. UVG archive structure

The archived packet counts apply to all three runs of each UVG input. Each archive matched the length and SHA-256 of the inspected file. Y zero packets record whether prediction was exact. Error packets encode nonzero magnitudes and any required sign. Cb and Cr include both packet types. Other bytes cover vectors, maps and framing.

The lower chart counts frame commands. A temporal command allows a mix of temporal and spatial tiles. These counts do not measure the fraction of pixels predicted temporally.


![UVG archive composition and luma prediction commands](figures/archive-components.svg)


| Input | Y zero | Y error | Cb + Cr | Vectors | Maps | Framing |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Beauty | 90,886,454 | 445,740,894 | 247,773,440 | 22,112 | 87,793 | 14,042 |
| Bosphorus | 136,769,785 | 221,199,119 | 141,082,193 | 581,863 | 460,703 | 18,967 |
| HoneyBee | 110,417,275 | 350,358,891 | 198,900,139 | 1,008 | 504,937 | 18,018 |
| Jockey | 119,519,624 | 306,251,508 | 180,219,445 | 54,487 | 90,088 | 14,310 |
| ReadySteadyGo | 127,491,737 | 265,736,727 | 163,796,614 | 558,130 | 352,086 | 17,454 |
| YachtRide | 127,505,534 | 259,827,708 | 153,960,728 | 760,023 | 418,084 | 17,602 |

Field and map columns include their payloads. Framing includes all four-byte blob lengths, per-frame commands, metadata, packet lengths, role selectors, group extents and the file header. All columns sum to complete archive bytes. See [packet totals](evidence/packets.csv), [3,600 frame records](evidence/frames.csv) and [78 indexed groups](evidence/groups.csv).

## 7. Benchmark protocol

### Measurement

The host ran Windows 11 on an Intel Core i9-11900K with eight physical cores and sixteen logical processors. The RC6 user build used automatic CPU dispatch. One command ran at a time. Each timed call included startup, reads, the codec and complete file output. Source preparation, SHA-256 checks and temporary file cleanup were outside the timed calls. No stage timers were enabled.

The three rounds over the 55 inputs began at offsets 0, 18 and 36 in the input list. Each encoder call was followed by a decode into a fresh raw file. The driver required a successful exit, the expected storage signature, matching raw size and SHA-256, stable archive hashes across repetitions and the expected user executable hash.

The 49 original inputs used a nominal 30 fps. Six progressive UVG files used 120 fps, each with 600 frames at 1920 × 1080 in planar 8-bit 4:2:0. Conversions to 4:2:2 preceded measurement. The converted bytes define those sources. Sample identity excludes source container headers, audio, orientation tags and clinical metadata.

### Frozen reference measurements

The comparison uses three retained trials per input and reference codec. These commands ran in earlier sessions on the same machine. For the four scans with extra FFV1 trials, the original first three remain the comparison set. Four legacy JPEG XL records have no executable digest. Their source, restored and archive digests remain available. Stored ZIP timestamps may change archive hashes between JPEG XL trials.

The external executable was FFmpeg 9.1 full build. FFV1 used level 3, `range_tab`, context 1, four slices, GOP 48 and slice CRC disabled. H.264 used libx264, medium preset, QP 0, GOP 48 and scene-cut detection disabled. Both preserved the source pixel format and used bitexact Matroska output. The grayscale comparison used lossless libjxl distance 0 and effort 9, one image per slice in an uncompressed ZIP. JPEG XL timings include bundling or extraction. Its overhead is 92 bytes per image plus 22 bytes per ZIP. The VHENG input DLLs and the external comparison executable are distinct dependencies.

### Interpretation

Inputs with the same subject in different pixel layouts are separate files. Some helped guide development. The three-run medians describe the recorded workloads. Input size, file caching, storage and other activity can affect these readings. A new codec or hardware configuration would require a new comparison.

Test Videos 2 and 3 are excluded before grouping. The 43 shorter inputs contain 41 videos and two grayscale scans. The 12 longer inputs contain seven videos and five grayscale sequences. The [8K report](8K.html) covers its own source preparation, FFV1 slice count and destination volume.

## 8. Reproduction

### Reproducing one UVG comparison

Run from the runtime directory with fresh destinations. Set `$src` to the location of the extracted clip. The external commands require the comparison tools on PATH.

~~~powershell
$src = 'C:\EILab_WENG\VHENG\UVG\Beauty_1920x1080_120fps_420_8bit_YUV.yuv'
.\VHENG.exe --compress $src beauty.vheng 1920x1080 yuv420p 120
.\VHENG.exe --decompress beauty.vheng beauty-vheng.yuv
$common = @('-nostdin','-v','error','-n','-xerror')
$inputArgs = @('-f','rawvideo','-pixel_format','yuv420p','-video_size',
  '1920x1080','-framerate','120','-i',$src,'-map','0:v:0','-map_metadata','-1')
$tail = @('-pix_fmt','+yuv420p','-fps_mode','passthrough',
  '-fflags','+bitexact','-flags:v','+bitexact')
ffmpeg @common @inputArgs -c:v ffv1 -level 3 -coder range_tab -context 1 `
  -g 48 -slices 4 -slicecrc 0 @tail beauty-ffv1.mkv
ffmpeg @common @inputArgs -c:v libx264 -preset medium -qp 0 -g 48 `
  -sc_threshold 0 @tail beauty-x264.mkv
foreach ($codec in 'ffv1','x264') {
  ffmpeg @common -i "beauty-$codec.mkv" -map 0:v:0 -fps_mode passthrough `
    -c:v rawvideo -pix_fmt +yuv420p -f rawvideo "beauty-$codec.yuv"
}
Get-FileHash -LiteralPath $src,'beauty-vheng.yuv','beauty-ffv1.yuv','beauty-x264.yuv'
~~~

Check each program's exit status and compare all four hashes. This example demonstrates the commands for one sequence. It does not reproduce the trial rotation or time the calls.

**UVG source.** A. Mercat, M. Viitanen and J. Vanne, [UVG dataset: 50/120fps 4K sequences for video codec analysis and development](https://doi.org/10.1145/3339825.3394937), ACM MMSys, 2020. These runs use the [Ultra Video Group 1080p downloads](https://ultravideo.fi/dataset.html). The provider lists [CC BY-NC 3.0](https://creativecommons.org/licenses/by-nc/3.0/). The listed ReadySetGo sequence has the local filename stem ReadySteadyGo. This package includes measurements and source hashes. Obtain the footage from the provider.

The [data dictionary](evidence/README.md) describes the [individual measurements](evidence/runs.csv), [summary](evidence/summary.csv) and [matched comparisons](evidence/comparisons.csv).
