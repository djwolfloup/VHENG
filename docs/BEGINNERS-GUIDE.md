# VHENG · Operating guide

**Format 50 RC6 · Windows x64 · User build F4364B7A · 18 December 2026**

Executable SHA-256 `f4364b7adabfed52b9004fc61eae6ee3bc0a6655512bd833e106b642cc0dd6f8`

VHENG is a lossless codec for decoded video samples and grayscale sequences. It writes a `.vheng` archive and restores the samples as tightly packed raw frames. The program selects an input layout once, encodes groups of up to 48 frames independently and writes them in order.

Keep the original media for audio, subtitles, other tracks, rotation information and the original container. Compare a raw source directly with the restored file. For a container, compare with the active samples from the same source decoder.

**Seven longer 1080p videos** · [Comparison and timing details](#seven-longer-1080p-videos) · [One-page PDF](VIDEO-386.pdf)

## Contents

- [1. Restore a known input](#1-restore-a-known-input)
- [2. Compress and restore a video](#2-compress-and-restore-a-video)
- [3. Supply a raw layout](#3-supply-a-raw-layout)
- [4. How the archive is built](#4-how-the-archive-is-built)
- [5. Reading the benchmark results](#5-reading-the-benchmark-results)
- [6. Per-input comparison charts](#6-per-input-comparison-charts)
- [7. Inside a UVG archive](#7-inside-a-uvg-archive)
- [8. Reference material](#8-reference-material)

### RC6 verification

On build A12C2EB0, all three runs on each of 57 inputs restored the original samples and produced repeatable archive digests. The main tables split processing times at 386 frames. The [8K supplement](8K.html) covers the two largest files separately.

## 1. Restore a known input

The [RC6 release notes](RELEASE-NOTES.md) describe the decoder update and the compatibility checks.

Extract the Windows package into a writable folder. Keep `VHENG.exe` with `avcodec-62.dll`, `avformat-62.dll`, `avutil-60.dll` and `swresample-6.dll`. Open PowerShell there. Run `.\VHENG.exe --help` to list commands.

The included depth sample provides a short installation test. Start in a directory where `demo.vheng` and `restored.yuv` do not exist.

~~~powershell
.\VHENG.exe --compress .\checks\depth-demo-32x24-gray16le.yuv demo.vheng 32x24 gray16le 30
.\VHENG.exe --info demo.vheng
.\VHENG.exe --decompress demo.vheng restored.yuv
Get-FileHash -Algorithm SHA256 -LiteralPath .\checks\depth-demo-32x24-gray16le.yuv, .\restored.yuv
~~~

Both raw files should contain 75,264 bytes and have the same SHA-256 digest.

`5b528e42e53eb8c90178c0df68639ed28511be0722821af35b6c598a66e0566e`

This build writes 1,116 bytes for the demo. Its 49 frames exercise one full group and a final group of one frame. The archive SHA-256 is

`882d2f986f59be090e956ee42db8e93c0b32721e255a5dce598b8670bbb5f06b`

### What the comparison proves

A matching hash verifies the sequence of active image bytes. The test covers both the last complete group and the last partial group. It does not check audio or recreate a source file's container, compression, timestamps in the raw output, rotation metadata or other tracks. Keep the source file whenever any of those are required.

The program reads a video stream from a supported file or accepts headerless samples directly. A lossy source has already discarded information before VHENG receives the decoded samples. For medical and depth data, keep calibration, spatial orientation and patient metadata separately.

## 2. Compress and restore a video

Use a fresh output name for each operation. These examples run from the folder containing `VHENG.exe`.

~~~powershell
.\VHENG.exe --compress input.mov capture.vheng
.\VHENG.exe --info capture.vheng
.\VHENG.exe --decompress capture.vheng capture.raw
~~~

The first command selects and decodes a video stream. The second reads the archive header. It reports the signature, dimensions, pixel format, frame count, bytes per frame and time base. The third decodes all groups and writes active image rows consecutively. Only a full decode checks the packet data.

### Folder operation

Start `VHENG.exe` without arguments. Use **1** to select the input folder, **2** to include or exclude subfolders and **3** to select the output folder. Use **4** to review the batch. Enter **1** to confirm or **2** to return. Choose **5** in the main menu to exit. Use the command line for restoration.

The application saves folder choices under `%LOCALAPPDATA%\VHENG\settings.json`. The output folder must exist. Resolve duplicate destination names and existing outputs before starting a batch. Source files remain in place.

### Reading the status line

During a run the console refreshes the elapsed time and completed frame count on one line. Completion reports the file name, elapsed time, output bytes, compression ratio and frame count. A redirected command writes a final line for each success. Developer diagnostics are disabled in the measured executable.

The ratio is active image bytes divided by archive bytes. For the demonstration, 75,264 ÷ 1,116 gives 67.44 to 1. The ratio compares against raw images. An archive can be larger than a previously compressed MP4.

### Check a failure

PowerShell exposes the program's exit status as `$LASTEXITCODE`. A nonzero value indicates failure. Check the reported file path, output collision, raw dimensions, pixel format and available disk space. Ctrl+C or Ctrl+Break requests cancellation. A job may take time to drain. VHENG publishes a completed file after finishing its temporary output.

## 3. Supply a raw layout

A headerless file carries no reliable width, height, pixel format or frame rate. Establish these from the producer. Use `--formats` for the exact pixel name. The following command describes the 1080p Beauty input.

~~~powershell
$clip = 'Beauty_1920x1080_120fps_420_8bit_YUV.yuv'
.\VHENG.exe --compress $clip beauty.vheng 1920x1080 yuv420p 120
.\VHENG.exe --info beauty.vheng
.\VHENG.exe --decompress beauty.vheng beauty-out.yuv
Get-FileHash -LiteralPath $clip,'beauty-out.yuv'
~~~

For batch processing, add a file named `vheng-yuv.json` beside the raw inputs. A [ready-to-use map](evidence/vheng-yuv.json) lists all six UVG inputs. Each subfolder with raw inputs needs its own map. Match each full file name to its actual layout. A missing entry causes a per-file message.

~~~json
{
  "Beauty_1920x1080_120fps_420_8bit_YUV.yuv": "1920x1080 yuv420p 120",
  "studio.yuv": "1920x1080 yuv422p10le 30000/1001",
  "scan.raw": "512x512 gray16le 30"
}
~~~

### Sample counts and storage


![A 4 by 4 luma patch and the samples in each corresponding chroma plane](figures/sampling.svg)

For 1920 × 1080 yuv420p the Y plane occupies 2,073,600 bytes. Cb and Cr each occupy 518,400. A 600-frame source therefore occupies 1,866,240,000 bytes. Ten-bit planar video stores each sample in a two-byte word. Packed and interleaved layouts can have different row sizes. Use the actual storage format and byte order.

A raw file can pass the whole-frame size check and still have the wrong channel order or frame rate. A matching byte hash alone cannot validate those choices.

## 4. How the archive is built

VHENG reads active video samples in source order. The encoder prepares one group at a time for dispatch. Eligible groups run in parallel. A group starts with spatial prediction and its own probabilities. Later frames can use the immediately preceding reconstruction in the same group. The decoder needs no earlier group to rebuild a group.

The limit on concurrent groups comes from the number of eligible physical CPU cores. With eight available cores, a 96-frame file offers two independent groups and a 600-frame file offers thirteen. Up to eight of the thirteen can be active at once. Worker availability, input preparation and ordered writes affect actual utilization.


![Video ingest, group encoding, ordered publication and reconstruction](figures/pipeline.svg)

### From a sample to a packet

The encoder predicts a value from reconstructed neighbours or from a corrected previous-frame reference. It records whether the prediction matched. For a miss it also records a bounded magnitude and a sign when needed. The reader repeats the prediction and adds the exact error. The probabilities evolve in sample order within the group.

A grayscale group with few distinct values may use a sorted table. A sample is then represented by its exact table index. A value appears in the output only after the decoder has mapped the index back to its original 16-bit word.


| Signature | Layouts | Coding domain |
| --- | --- | --- |
| QB016 | 45 | 8-bit components, including packed 4:2:2 and 8-bit Bayer |
| QQ016 | 34 | 10-bit components stored in words, including P010 |
| QD016 | 2 | 16-bit grayscale, in either byte order |
| QW016 | 108 | Other addressable integer words through 16 bits |
| QS016 | 62 | Active bytes of remaining layouts, including packed bit fields, floating point and indexed images |

The five signatures describe storage and prediction. The application chooses one from the input layout. Use the [input reference](FORMAT50-UPDATE.md) for the 251-name list and the [technical manual](TECHNICAL-MANUAL.html) for the packet grammar.

## 5. Reading the benchmark results

### Seven longer 1080p videos

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

![Total archive size and mean encode and decode seconds for the seven 1080p videos](figures/video-386.svg)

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

### Full benchmark suite

RC6 build A12C2EB0 completed **171 lossless round trips on 57 inputs**. Every decoded length and SHA-256 matched the native source. All three runs of each input produced the same archive length and SHA-256. The installed encoder used 48-frame groups with diagnostics off.

The main comparison covers **48 videos and seven grayscale sequences**. [Test Videos 2 and 3](8K.html) have a separate 8K report. All headline sizes, counts of wins, mean times and throughput figures below exclude them. Each FFV1, x264 and JPEG XL result comes from the frozen comparison records for the same source hash.

### Complete files

| Inputs | Reference | RC6 smaller | RC6 bytes | Reference bytes | Saved |
| --- | --- | ---: | ---: | ---: | ---: |
| All 55 | FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| Video | FFV1 | 48/48 | 6,309,073,551 | 6,572,332,326 | 4.01% |
| Video | x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| Grayscale | FFV1 | 7/7 | 302,154,315 | 344,283,305 | 12.24% |
| Grayscale | JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |

Each input contributes one complete archive per codec. Savings divide the total bytes saved by the corresponding reference total. The video and grayscale rows partition the first row. The x264 rows cover video, and JPEG XL effort 9 covers grayscale. JPEG XL was smaller on CT colonography and the 448-slice brain MRI.

### Processing time by length

Each time pair gives **encode / decode seconds per input**. For each input and codec, take the median of three encodes and the median of three decodes separately. Average those medians within a row, giving each input equal weight. The 386-frame boundary is a reporting rule. The codec still starts a group every 48 frames.

| Material | Frames | Files | RC6 (s) | FFV1 (s) | Other | Other (s) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 41 | 3.156 / 3.061 | 1.254 / 1.433 | x264 | 2.029 / 0.861 |
| Video | 386+ | 7 | 11.492 / 9.052 | 9.192 / 8.608 | x264 | 15.084 / 4.561 |
| Grayscale | Under 386 | 2 | 0.246 / 0.214 | 0.120 / 0.123 | JPEG XL 9 | 14.082 / 1.032 |
| Grayscale | 386+ | 5 | 1.447 / 1.247 | 1.408 / 0.895 | JPEG XL 9 | 114.451 / 5.872 |

On the seven longer videos, RC6 averaged 9.052 seconds to decode, compared with 8.608 for FFV1 and 4.561 for x264. RC6 encoded these files in less time than x264 on average. On the 41 shorter videos, both reference codecs were faster in both directions. All nine 10-bit videos are in this shorter set.

### Timing chart

Within each row, the longest bar for each operation sets its scale. The numbers are mean seconds per input, calculated from the medians above.


![Mean encode and decode seconds by sequence length and material](figures/timing-bands.svg)

The shorter and longer sets differ in content, resolution and layout. A 96-frame file offers two independent groups. Test Video 1 offers nine and each UVG input offers thirteen. These results describe complete processes on one eight-core machine. They cannot isolate the effect of concurrency or a single decoder optimization.

[Benchmark report](BENCHMARKS.html) · [8K results](8K.html) · [Individual trials](evidence/runs.csv) · [Timing groups](evidence/timings.csv)

## 6. Per-input comparison charts

Each bar uses the largest value for that input and metric as its scale. Shorter bars indicate fewer bytes or less elapsed time. Ratios divide raw bytes by RC6 bytes. Positive savings favor RC6. Times are three-run medians.

### UVG 1080p · 120 fps · 386+ frames

Each input has 600 frames. At 48 frames per group, twelve groups are full and the last holds 24 frames.


![UVG 1080p · 120 fps · 386+ frames](figures/uvg.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Beauty | 2.38× | +0.81% | +6.38% |
| Bosphorus | 3.73× | +1.80% | +8.31% |
| HoneyBee | 2.83× | +1.69% | +6.24% |
| Jockey | 3.08× | +0.34% | +8.43% |
| ReadySteadyGo | 3.34× | +2.56% | +5.43% |
| YachtRide | 3.44× | +0.42% | +12.09% |

### 8-bit 4:2:0 · Test Video 1 · 386+ frames

This 398-frame camera recording contains eight full groups and one group of 14 frames.


![8-bit 4:2:0 · Test Video 1 · 386+ frames](figures/video-tv1.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| VHENG Test Video 1 | 6.26× | +7.22% | +6.15% |

#### Test Video 1 measurements

Each trial used the same raw 1920 × 1080 source. Times include writing the complete output. Every restored file matched the original samples.

| Codec | Run | Bytes | Encode (s) | Decode (s) |
| --- | ---: | ---: | ---: | ---: |
| VHENG RC6 | 1 | 197,776,048 | 6.357 | 4.570 |
| VHENG RC6 | 2 | 197,776,048 | 6.467 | 4.547 |
| VHENG RC6 | 3 | 197,776,048 | 6.949 | 4.845 |
| FFV1 | 1 | 213,169,975 | 4.165 | 6.239 |
| FFV1 | 2 | 213,169,975 | 4.977 | 4.229 |
| FFV1 | 3 | 213,169,975 | 4.125 | 6.819 |
| x264 lossless | 1 | 210,735,591 | 6.550 | 1.508 |
| x264 lossless | 2 | 210,735,591 | 6.191 | 1.482 |
| x264 lossless | 3 | 210,735,591 | 6.387 | 1.559 |

### 16-bit · Depth and larger volumes · 386+ frames

Freiburg contains 595 depth frames. The four medical volumes have 390 to 493 slices. These comparisons cover sample arrays only.


![16-bit · Depth and larger volumes · 386+ frames](figures/volume-16.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs JPEG XL 9 |
|---|---:|---:|---:|
| Freiburg Desk | 19.83× | +53.50% | +2.70% |
| CT colonography | 2.61× | +3.58% | -1.89% |
| Lung CT | 3.07× | +11.53% | +7.64% |
| Brain MRI · 448 slices | 3.22× | +2.19% | -0.85% |
| Breast MRI | 8.82× | +18.83% | +14.09% |

### 8-bit 4:2:0 · USTC, first set · Under 386 frames

Each sequence contains two complete groups. Measured time includes starting the program.


![8-bit 4:2:0 · USTC, first set · Under 386 frames](figures/video-420-a.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Badminton | 5.27× | +1.84% | +16.04% |
| BasketballDrill | 4.68× | +3.83% | +14.85% |
| BasketballPass | 4.57× | +1.72% | +13.93% |
| BicycleDriving | 6.77× | +1.62% | +26.44% |
| Dancing | 4.84× | +10.11% | +15.37% |

### 8-bit 4:2:0 · USTC, second set · Under 386 frames

The source bytes cover one full luma plane and two quarter-size chroma planes.


![8-bit 4:2:0 · USTC, second set · Under 386 frames](figures/video-420-b.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| FourPeople | 5.02× | +9.68% | +14.68% |
| ParkWalking | 5.92× | +7.74% | +19.35% |
| Running | 4.48× | +4.61% | +10.90% |
| ShakingHands | 4.57× | +10.98% | +12.70% |
| Snooker | 6.23× | +2.80% | +17.01% |

### 8-bit 4:2:2 · USTC, first set · Under 386 frames

The ten main 4:2:2 inputs were converted from 4:4:4 before timing. Each test checks the converted source.


![8-bit 4:2:2 · USTC, first set · Under 386 frames](figures/video-422-a.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Badminton | 6.79× | +3.47% | +20.67% |
| BasketballDrill | 5.88× | +5.03% | +22.34% |
| BasketballPass | 5.85× | +3.44% | +19.84% |
| BicycleDriving | 8.45× | +3.77% | +29.50% |
| Dancing | 5.84× | +10.20% | +17.92% |

### 8-bit 4:2:2 · USTC, second set · Under 386 frames

The chroma planes have half the luma width and the full luma height.


![8-bit 4:2:2 · USTC, second set · Under 386 frames](figures/video-422-b.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| FourPeople | 6.35× | +9.67% | +18.08% |
| ParkWalking | 7.34× | +8.80% | +23.29% |
| Running | 5.65× | +5.42% | +14.60% |
| ShakingHands | 5.89× | +11.50% | +16.43% |
| Snooker | 8.10× | +4.45% | +19.70% |

### 4:2:2 · Separate conversion tests · Under 386 frames

The two 8-bit pilots use different filtering from the ten main conversions. The two 10-bit sequences use the first 96 frames of their 4:2:0 sources.


![4:2:2 · Separate conversion tests · Under 386 frames](figures/video-422-pilot.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| BasketballPass · pilot | 5.88× | +3.38% | +20.11% |
| ShakingHands · pilot | 5.91× | +11.49% | +16.54% |
| DrivingPOV | 3.85× | +9.58% | +9.83% |
| RollerCoaster | 4.43× | +6.91% | +8.85% |

### 8-bit 4:4:4 · USTC, first set · Under 386 frames

All three planes have the same dimensions. The codec receives the supplied 4:4:4 samples directly.


![8-bit 4:4:4 · USTC, first set · Under 386 frames](figures/video-444-a.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Badminton | 10.05× | +6.41% | +28.49% |
| BasketballDrill | 8.48× | +7.43% | +30.90% |
| BasketballPass | 8.55× | +6.14% | +29.18% |
| BicycleDriving | 12.52× | +6.91% | +37.65% |
| Dancing | 8.10× | +11.74% | +26.67% |

### 8-bit 4:4:4 · USTC, second set · Under 386 frames

Matching titles in different sampling layouts have different source hashes. Compare codecs within one layout.


![8-bit 4:4:4 · USTC, second set · Under 386 frames](figures/video-444-b.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| FourPeople | 9.26× | +11.68% | +26.68% |
| ParkWalking | 10.52× | +11.14% | +32.57% |
| Running | 8.16× | +7.61% | +24.31% |
| ShakingHands | 8.71× | +13.16% | +26.62% |
| Snooker | 12.04× | +7.87% | +26.14% |

### 10-bit 4:2:0 · Video · Under 386 frames

These inputs store a ten-bit sample in a two-byte word. MeridianShore contains one full group and a one-frame tail.


![10-bit 4:2:0 · Video · Under 386 frames](figures/video-10.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Bear | 7.25× | +20.14% | +18.48% |
| DrivingPOV | 3.22× | +7.69% | +0.12% |
| MeridianShore | 3.89× | +3.96% | +7.24% |
| RollerCoaster | 3.75× | +4.34% | +1.30% |

### 10-bit 4:2:0 · Conformance clips · Under 386 frames

DBLK contains only eight frames. Startup and disk activity can dominate short trials.


![10-bit 4:2:0 · Conformance clips · Under 386 frames](figures/test-10.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| DBLK | 3.41× | +17.92% | +0.26% |
| WP | 15.97× | +47.87% | +20.08% |
| WPP | 8.70× | +47.75% | +16.56% |

### 16-bit · Stanford CT and MRI · Under 386 frames

The 113-slice CT and 109-slice MR volumes use a grayscale plane. JPEG XL includes the stored ZIP.


![16-bit · Stanford CT and MRI · Under 386 frames](figures/gray-16.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs JPEG XL 9 |
|---|---:|---:|---:|
| CT Head · Stanford | 3.54× | +9.22% | +2.30% |
| MR Brain · Stanford | 2.46× | +4.59% | +3.98% |

## 7. Inside a UVG archive

The archived packet counts apply to all three runs of each UVG input. Each archive matched the length and SHA-256 of the inspected file. Y zero packets record whether prediction was exact. Error packets encode nonzero magnitudes and any required sign. Cb and Cr include both packet types. Other bytes cover vectors, maps and framing.

The lower chart counts frame commands. A temporal command allows a mix of temporal and spatial tiles. These counts do not measure the fraction of pixels predicted temporally.


![UVG archive composition and luma prediction commands](figures/archive-components.svg)

Beauty used same-position mode on 533 frames. Bosphorus used a quarter-pixel field on 587. Both still used a spatial opening for each group. These choices require no separate search at decode time. The decoder reads the supplied commands and maps, restores any field and applies the specified prediction.

## 8. Reference material

The [benchmark report](BENCHMARKS.html) gives the settings and exact sizes. The [technical manual](TECHNICAL-MANUAL.html) explains how the reader recovers samples. For timing ranges and individual run hashes, use [summary.csv](evidence/summary.csv) and [runs.csv](evidence/runs.csv).

The six UVG files use 120 fps. The other 49 files use 30 fps and include two pilot conversions of titles also present in the ten-file 4:2:2 collection. Distinct layouts and source hashes are counted separately. Several short or low-resolution tests primarily exercise format handling. The measured performance applies to the named executable and machine.

**UVG source.** A. Mercat, M. Viitanen and J. Vanne, [UVG dataset: 50/120fps 4K sequences for video codec analysis and development](https://doi.org/10.1145/3339825.3394937), ACM MMSys, 2020. These runs use the [Ultra Video Group 1080p downloads](https://ultravideo.fi/dataset.html). The provider lists [CC BY-NC 3.0](https://creativecommons.org/licenses/by-nc/3.0/). The listed ReadySetGo sequence has the local filename stem ReadySteadyGo. This package includes measurements and source hashes. Obtain the footage from the provider.
