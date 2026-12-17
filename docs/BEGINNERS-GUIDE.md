# VHENG operating guide

Format 50 RC4 · Windows x64

VHENG compresses decoded video frames and grayscale image sequences into a lossless `.vheng` archive. Decompression writes the active sample bytes in their original plane order to a raw file. For raw input, the restored file should match the original byte for byte.

<a id="s1"></a>

## 1. Installation and verification

Extract the Windows x64 package to a writable directory. Keep `VHENG.exe` and the four supplied DLLs together. Open PowerShell in that directory and run `.\VHENG.exe --help`. The first line should identify Format 50 RC4.

### Verify the supplied sample

Use unused output names. The demonstration file is a little-endian, 16-bit grayscale sequence.

~~~powershell
.\VHENG.exe --compress .\depth-demo-32x24-gray16le.yuv demo.vheng 32x24 gray16le 30
.\VHENG.exe --decompress demo.vheng restored.yuv
Get-FileHash .\depth-demo-32x24-gray16le.yuv, .\restored.yuv -Algorithm SHA256
~~~

The 49 frames form groups of 48 and 1. Each raw file contains 75,264 bytes. The archive contains 1,116 bytes. The input and restored files must both have SHA-256

`5b528e42e53eb8c90178c0df68639ed28511be0722821af35b6c598a66e0566e`

The SHA-256 of `demo.vheng` is

`882d2f986f59be090e956ee42db8e93c0b32721e255a5dce598b8670bbb5f06b`

### Scope of lossless reconstruction

For MP4 and other containers, the reference is the decoded video stream. A comparison with the original MP4 file will give different hashes. A lossless archive can exceed the size of an already compressed movie.

The archive records video timestamps and selected frame attributes. Raw output contains samples only. Retain the original files for audio, subtitles, rotation metadata, container structure or acquisition records. For medical volumes, keep the DICOM or NIfTI data and its interpretation metadata.

### Document index

- [Input and output](#s2)
- [Prediction and group processing](#s3)
- [Benchmark protocol and totals](#s4)
- [Per-file comparisons](#s5)
- [Packet sizes and frame costs](#s6)
- [Supplemental reference results](#s7)

<a id="s2"></a>

## 2. Input and output

### Container input

~~~powershell
.\VHENG.exe --compress .\input.mp4 .\recording.vheng
.\VHENG.exe --decompress .\recording.vheng .\recording.yuv
~~~

VHENG selects a video stream through FFmpeg. The frame dimensions and pixel format must remain constant. For viewing the restored file, set the raw reader to the original coded dimensions, pixel format and intended playback rate.

### Headerless input

Supply width, height, pixel format and frame rate in that order. A rational rate such as `30000/1001` is valid. The raw byte count must be an integral number of frames.

~~~powershell
.\VHENG.exe --compress .\clip.yuv .\clip.vheng 1920x1080 yuv420p 30
.\VHENG.exe --compress .\hdr.yuv .\hdr.vheng 1280x720 yuv420p10le 60000/1001
.\VHENG.exe --compress .\scan.yuv .\scan.vheng 512x512 gray16le 30
~~~

| Raw format | Plane order and storage | Bytes per frame |
|---|---|---:|
| `yuv420p` | Y, Cb, Cr in 8-bit samples | 1.5 × W × H |
| `yuv444p` | Y, Cb, Cr in 8-bit samples | 3 × W × H |
| `yuv420p10le` | Y, Cb, Cr in 16-bit little-endian words | 3 × W × H |
| `gray16le` | One plane of 16-bit little-endian words | 2 × W × H |

W and H are the frame width and height in pixels. The 4:2:0 formulas assume even dimensions. For odd dimensions, round each halved chroma dimension up. A byte count alone cannot distinguish formats with the same frame size.

### Batch operation

Run `.\VHENG.exe` without arguments. Select the input folder (1), subfolder handling (2), output folder (3) and raw settings (4). Review the proposed jobs (5) and confirm compression (1). Use 6 to exit from the main menu.

For raw files with different layouts, put `vheng-yuv.json` in the input directory. The keys are filenames.

~~~json
{
  "clip.yuv": "1920x1080 yuv420p 30",
  "scan.yuv": "512x512 gray16le 30"
}
~~~

### Error handling

Use a new destination if the target exists. For a raw frame-size error, check plane order, sample width, dimensions and trailing data. If the reader rejects a signature, check which build produced the file. A successful decode does not replace a source hash check.

<a id="s3"></a>

## 3. Prediction and group processing


![Group construction and reconstruction in source order](figures/pipeline.svg)


The encoder starts a group every 48 frames. Only the last group can be shorter. Each group starts with a spatially predicted frame and its own probability state. Groups can run in parallel. Predictions and probability updates within a stream follow the same order during encoding and decoding.

### Sample reconstruction

The spatial predictor uses the left, upper and upper-left reconstructed samples. It constrains the planar estimate to the interval between the left and upper samples. A temporal tile uses the preceding frame and a correction from reconstructed neighbours.

If the predicted value is 102 and the input is 103, the zero packet records a miss. The error packet supplies +1. The decoder restores 103 by addition. Fractional motion changes the prediction. Stored sample values retain their original precision.

| Stream | Production rule |
|---|---|
| QB016 · byte planes | Eligible 8-bit video can use full 16 × 16 luma tile scoring and quarter-pixel displacement. Chroma can use its own same-position map. |
| QQ016 · 10-bit 4:2:0 | Uses the video search with native values up to 1,023. The storage mode preserves the remaining bits in each word. A group of exact multiples of four up to 1,020 can use reversible byte coding. |
| QD016 · 16-bit gray | Native tiles can use local quarter-pixel offsets. A sparse group may use spatial coding of sorted value indices and an exact restoration table. |

### Available parallelism

A 96-frame input supplies two groups. A 398-frame input supplies nine. The number of active groups is limited by eligible physical cores. Independent plane and motion tasks can also use workers. A short input can therefore show lower CPU utilization than a longer sequence on the same machine.

<a id="s4"></a>

## 4. Benchmark protocol and totals

The comparison covers **35 inputs and 5,601 frames or slices**. RC4 used fewer bytes than FFV1 on 35 of 35 files and fewer than lossless x264 on 28 of 28 video files. Each decoded sample stream matched its source in length and SHA-256. These results apply to the listed inputs, settings and executable.

All methods received the same raw samples for each input. Files include the archive or Matroska container. The reference settings were FFV1 level 3, range coding, context 1, four slices and one pass, and x264 lossless at QP 0, medium preset. All used 48-frame intervals. The 16-bit comparison used FFV1.

### Complete file sizes


| Input class | Files | RC4 bytes | FFV1 bytes | Saving | x264 bytes | Saving |
|---|---:|---:|---:|---:|---:|---:|
| 8-bit 4:2:0 | 11 | 779,377,770 | 830,478,304 | 6.15% | 901,758,751 | 13.57% |
| 8-bit 4:4:4 | 10 | 633,690,648 | 697,614,185 | 9.16% | 890,053,245 | 28.80% |
| 10-bit 4:2:0 | 7 | 323,808,474 | 354,545,532 | 8.67% | 339,956,528 | 4.75% |
| 16-bit gray | 7 | 303,614,076 | 344,283,305 | 11.81% | — | — |


Savings are relative to the named reference, calculated from summed byte counts. Each file contributes once. Large inputs have more weight in these totals.

### Elapsed seconds


| Input class | RC4 E / D | FFV1 E / D | x264 E / D |
|---|---:|---:|---:|
| 8-bit 4:2:0 | 52.72 / 51.55 | 28.91 / 19.79 | 26.31 / 9.79 |
| 8-bit 4:4:4 | 47.04 / 46.33 | 23.55 / 20.89 | 27.08 / 10.22 |
| 10-bit 4:2:0 | 17.99 / 17.72 | 6.76 / 5.62 | 7.22 / 4.06 |
| 16-bit gray | 8.68 / 8.41 | 7.25 / 4.72 | — |


E and D are encode and decode seconds. Each cell sums one time per input, using the median when repeated. Measurements on an Intel Core i9-11900K include process startup and file I/O. Preparation of raw inputs and verification are outside the timed interval.

On DrivingPOV, RC4 saved 138,289 bytes (0.12%) against x264. On Freiburg Desk it saved 21,212,882 bytes (53.50%) against FFV1. The two comparisons involve different signals and reference methods.

### Reading the per-file charts

Bars start at zero. Each input has a separate scale for each column. Within a column, the longest bar represents the largest value for that input. Labels give the complete byte count and elapsed seconds. Lower values indicate smaller files or shorter execution times.

The technical manual documents the test commands. The evidence directory contains individual timings and SHA-256 values in `runs.csv`, per-method summaries in `summary.csv` and the source descriptions in `inputs.csv`.

<a id="s5"></a>

## 5.1 8-bit 4:2:0 video, set 1

Test Video 1 contains 398 frames. It provides nine groups to the scheduler. Each 96-frame sequence provides two. Bars are scaled within each input and column. Repeated timings are medians.


![8-bit 4:2:0 video, set 1 with complete sizes and elapsed times](figures/video-420-a.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| Test Video 1 | 73,477,422 | 95,119,380 | 28,652,361 | 526,885 | 6.26 |
| Badminton 4:2:0 | 19,786,865 | 29,232,835 | 7,573,542 | 66,579 | 5.27 |
| BasketballDrill 4:2:0 | 18,235,752 | 34,350,591 | 11,171,736 | 110,415 | 4.68 |
| BasketballPass 4:2:0 | 18,558,591 | 37,002,969 | 9,718,195 | 76,060 | 4.57 |
| BicycleDriving 4:2:0 | 19,448,767 | 17,558,425 | 7,069,935 | 15,211 | 6.77 |
| Dancing 4:2:0 | 18,595,236 | 32,897,281 | 10,081,947 | 105,368 | 4.84 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s5-2"></a>

## 5.2 8-bit 4:2:0 video, set 2

Each source has 96 frames. Luma uses full resolution. Each chroma plane has half the width and half the height. Bars are scaled within each input and column. Repeated timings are medians.


![8-bit 4:2:0 video, set 2 with complete sizes and elapsed times](figures/video-420-b.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| FourPeople 4:2:0 | 19,496,242 | 33,438,939 | 6,483,137 | 119,302 | 5.02 |
| ParkWalking 4:2:0 | 19,164,224 | 23,118,834 | 8,127,919 | 52,168 | 5.92 |
| Running 4:2:0 | 18,349,668 | 40,743,891 | 7,422,698 | 158,755 | 4.48 |
| ShakingHands 4:2:0 | 17,295,099 | 41,473,834 | 6,481,078 | 115,496 | 4.57 |
| Snooker 4:2:0 | 20,193,652 | 23,100,521 | 4,550,054 | 59,911 | 6.23 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s5-3"></a>

## 5.3 8-bit 4:4:4 video, set 1

The three planes have equal dimensions. Source values can differ between the two sampling formats even for a shared title. Bars are scaled within each input and column. Repeated timings are medians.


![8-bit 4:4:4 video, set 1 with complete sizes and elapsed times](figures/video-444-a.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| Badminton 4:4:4 | 19,495,176 | 30,664,576 | 9,182,425 | 58,672 | 10.05 |
| BasketballDrill 4:4:4 | 17,986,071 | 35,493,955 | 16,864,652 | 109,062 | 8.48 |
| BasketballPass 4:4:4 | 18,417,837 | 37,908,969 | 13,486,081 | 65,859 | 8.55 |
| BicycleDriving 4:4:4 | 19,380,401 | 20,102,263 | 8,187,454 | 11,829 | 12.52 |
| Dancing 4:4:4 | 18,524,121 | 33,926,222 | 21,106,574 | 150,856 | 8.10 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s5-4"></a>

## 5.4 8-bit 4:4:4 video, set 2

The comparison uses the native 4:4:4 files. No chroma resampling was applied. Bars are scaled within each input and column. Repeated timings are medians.


![8-bit 4:4:4 video, set 2 with complete sizes and elapsed times](figures/video-444-b.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| FourPeople 4:4:4 | 19,432,444 | 34,668,954 | 10,227,134 | 142,911 | 9.26 |
| ParkWalking 4:4:4 | 18,809,301 | 24,827,364 | 13,049,782 | 59,811 | 10.52 |
| Running 4:4:4 | 18,239,140 | 41,613,669 | 13,205,228 | 140,707 | 8.16 |
| ShakingHands 4:4:4 | 17,115,248 | 43,018,392 | 8,290,643 | 121,105 | 8.71 |
| Snooker 4:4:4 | 19,726,194 | 24,345,993 | 5,489,390 | 44,183 | 12.04 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s5-5"></a>

## 5.5 10-bit 4:2:0 video

DrivingPOV and RollerCoaster use 130 frames each. MeridianShore uses 49 frames. Bear is a decoded HEVC sequence. Bars are scaled within each input and column. Repeated timings are medians.


![10-bit 4:2:0 video with complete sizes and elapsed times](figures/video-10.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| DrivingPOV | 4,921,699 | 73,127,049 | 33,285,863 | 198,396 | 3.22 |
| RollerCoaster | 6,973,680 | 57,942,112 | 30,832,604 | 193,399 | 3.75 |
| MeridianShore | 4,321,012 | 56,220,026 | 17,781,465 | 88,809 | 3.89 |
| Bear | 7,879,325 | 14,903,269 | 8,318,620 | 189,735 | 7.25 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s5-6"></a>

## 5.6 10-bit conformance inputs

These short or low-resolution HEVC conformance inputs test native ten-bit processing. Process startup can dominate the shortest timings. Bars are scaled within each input and column. Repeated timings are medians.


![10-bit conformance inputs with complete sizes and elapsed times](figures/test-10.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| WP | 1,874,181 | 2,316,457 | 577,559 | 32,749 | 15.97 |
| WPP | 313,231 | 1,000,676 | 334,490 | 3,788 | 8.70 |
| DBLK | 9,509 | 122,358 | 45,785 | 628 | 3.41 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s5-7"></a>

## 5.7 16-bit gray volumes and depth

CT Head and MR Brain use native words throughout. All 13 Freiburg groups use a reversible sorted palette. Bars are scaled within each input and column. Repeated timings are medians.


![16-bit gray volumes and depth with complete sizes and elapsed times](figures/gray-16.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| CT Head | 205,685 | 3,970,275 | 0 | 9,592 | 3.54 |
| MR Brain | 72,872 | 5,778,921 | 0 | 1,138 | 2.44 |
| Freiburg Desk | 13,146,939 | 5,281,948 | 0 | 9,699 | 19.83 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s5-8"></a>

## 5.8 16-bit independent volumes

Chest CT and CT colonography use native words. Brain MRI and breast MRI contain both native and palette groups. Each image corresponds to one slice. Bars are scaled within each input and column. Repeated timings are medians.


![16-bit independent volumes with complete sizes and elapsed times](figures/volume-16.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| Chest CT | 2,485,885 | 81,737,591 | 0 | 221,911 | 3.06 |
| CT colonography | 2,829,081 | 83,701,280 | 0 | 106,262 | 2.61 |
| Brain MRI | 5,878,010 | 79,470,420 | 0 | 70,023 | 3.21 |
| Breast MRI | 2,459,474 | 16,140,635 | 0 | 36,435 | 8.40 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

<a id="s6"></a>

## 6. Packet sizes and frame costs

The upper bar divides one complete RC4 file by packet role. Zero packets record whether each prediction was exact. Error packets describe the signed differences for misses. Cb and Cr combine both roles on the chroma planes. Framing includes metadata and value lengths. Field, map and palette totals include their four-byte lengths.

The lower trace plots each frame’s bytes in storage order. Shading alternates at each 48-frame boundary. Each trace uses its own vertical scale. Frame totals exclude the file and group prefixes. A group’s palette is charged to its opening frame.


![Archive composition in bytes and frame payloads in source order](figures/archive-components.svg)


<a id="s7"></a>

## 7. Supplemental reference results

The external measurements below are earlier, single-run reference results on the same input hashes. RC4 results use the current executable and three runs. Each JPEG XL comparison uses lossless effort 9. CT Head and MR Brain use one image per slice in a stored ZIP. Freiburg uses sorted indices and full restoration tables in both reference workflows. Packaging and rank conversion are included. The tests were run separately, so time comparisons are indicative. These references are excluded from the primary totals.


![Supplemental lossless reference measurements](figures/external.svg)


The difference between the two Freiburg workflows includes their coding and packaging costs. Both reference methods include the same 6,539 bytes of rank tables. The external observations are recorded in `external-reference.csv`.

### Reference documents

- [Technical manual](TECHNICAL-MANUAL.md) covers production algorithms, archive layout, verification and test methods.
- [Benchmark record](BENCHMARKS.md) lists the complete comparison tables.
- [Release checksums](https://github.com/djwolfloup/VHENG/releases/download/format50-rc4/SHA256SUMS.txt) cover all three distribution archives.
