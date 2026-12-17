# VHENG Format 50 RC4 benchmark record

The comparison covers **35 inputs and 5,601 frames or slices**. RC4 used fewer bytes than FFV1 on 35 of 35 files and fewer than lossless x264 on 28 of 28 video files. Each decoded sample stream matched its source in length and SHA-256. These results apply to the listed inputs, settings and executable.


| Input class | Files | RC4 bytes | FFV1 bytes | Saving | x264 bytes | Saving |
|---|---:|---:|---:|---:|---:|---:|
| 8-bit 4:2:0 | 11 | 779,377,770 | 830,478,304 | 6.15% | 901,758,751 | 13.57% |
| 8-bit 4:4:4 | 10 | 633,690,648 | 697,614,185 | 9.16% | 890,053,245 | 28.80% |
| 10-bit 4:2:0 | 7 | 323,808,474 | 354,545,532 | 8.67% | 339,956,528 | 4.75% |
| 16-bit gray | 7 | 303,614,076 | 344,283,305 | 11.81% | — | — |


Savings are byte-weighted within the input class, measured against the reference immediately to the left. All times below are wall seconds. A single run is reported directly. For repeated measurements the table gives a median. Raw frame hashes, individual times and archive hashes are recorded in [runs.csv](evidence/runs.csv).

## 8-bit 4:2:0 video, set 1

Test Video 1 contains 398 frames. It provides nine groups to the scheduler. Each 96-frame sequence provides two.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| Test Video 1 | RC4 | 398 | 3 | 197,776,048 | 8.954 | 6.459 | 0 |
| Test Video 1 | FFV1 | 398 | 3 | 213,169,975 | 4.165 | 6.239 | 15,393,927 |
| Test Video 1 | x264 | 398 | 3 | 210,735,591 | 6.387 | 1.508 | 12,959,543 |
| Badminton 4:2:0 | RC4 | 96 | 1 | 56,659,821 | 5.261 | 4.277 | 0 |
| Badminton 4:2:0 | FFV1 | 96 | 1 | 57,723,786 | 3.707 | 1.282 | 1,063,965 |
| Badminton 4:2:0 | x264 | 96 | 1 | 67,482,226 | 2.000 | 0.795 | 10,822,405 |
| BasketballDrill 4:2:0 | RC4 | 96 | 1 | 63,868,494 | 3.940 | 4.563 | 0 |
| BasketballDrill 4:2:0 | FFV1 | 96 | 1 | 66,415,377 | 1.220 | 1.520 | 2,546,883 |
| BasketballDrill 4:2:0 | x264 | 96 | 1 | 75,011,146 | 2.003 | 0.866 | 11,142,652 |
| BasketballPass 4:2:0 | RC4 | 96 | 1 | 65,355,815 | 5.231 | 4.545 | 0 |
| BasketballPass 4:2:0 | FFV1 | 96 | 1 | 66,500,882 | 3.859 | 1.387 | 1,145,067 |
| BasketballPass 4:2:0 | x264 | 96 | 1 | 75,929,042 | 1.990 | 0.862 | 10,573,227 |
| BicycleDriving 4:2:0 | RC4 | 96 | 3 | 44,092,338 | 3.329 | 3.715 | 0 |
| BicycleDriving 4:2:0 | FFV1 | 96 | 3 | 44,819,920 | 0.922 | 1.029 | 727,582 |
| BicycleDriving 4:2:0 | x264 | 96 | 3 | 59,940,000 | 2.117 | 0.709 | 15,847,662 |
| Dancing 4:2:0 | RC4 | 96 | 1 | 61,679,832 | 4.227 | 4.572 | 0 |
| Dancing 4:2:0 | FFV1 | 96 | 1 | 68,620,764 | 1.249 | 1.486 | 6,940,932 |
| Dancing 4:2:0 | x264 | 96 | 1 | 72,883,694 | 2.094 | 0.835 | 11,203,862 |


![8-bit 4:2:0 video, set 1](figures/video-420-a.svg)

## 8-bit 4:2:0 video, set 2

Each source has 96 frames. Luma uses full resolution. Each chroma plane has half the width and half the height.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| FourPeople 4:2:0 | RC4 | 96 | 1 | 59,537,620 | 5.757 | 4.680 | 0 |
| FourPeople 4:2:0 | FFV1 | 96 | 1 | 65,922,106 | 3.922 | 1.440 | 6,384,486 |
| FourPeople 4:2:0 | x264 | 96 | 1 | 69,781,978 | 2.002 | 0.793 | 10,244,358 |
| ParkWalking 4:2:0 | RC4 | 96 | 1 | 50,463,145 | 3.654 | 4.137 | 0 |
| ParkWalking 4:2:0 | FFV1 | 96 | 1 | 54,694,207 | 1.066 | 1.276 | 4,231,062 |
| ParkWalking 4:2:0 | x264 | 96 | 1 | 62,571,867 | 1.914 | 0.840 | 12,108,722 |
| Running 4:2:0 | RC4 | 96 | 1 | 66,675,012 | 4.200 | 5.042 | 0 |
| Running 4:2:0 | FFV1 | 96 | 1 | 69,899,900 | 3.901 | 1.457 | 3,224,888 |
| Running 4:2:0 | x264 | 96 | 1 | 74,829,263 | 1.997 | 0.890 | 8,154,251 |
| ShakingHands 4:2:0 | RC4 | 96 | 1 | 65,365,507 | 4.294 | 5.261 | 0 |
| ShakingHands 4:2:0 | FFV1 | 96 | 1 | 73,427,367 | 1.244 | 1.487 | 8,061,860 |
| ShakingHands 4:2:0 | x264 | 96 | 1 | 74,872,741 | 1.922 | 0.932 | 9,507,234 |
| Snooker 4:2:0 | RC4 | 96 | 1 | 47,904,138 | 3.867 | 4.297 | 0 |
| Snooker 4:2:0 | FFV1 | 96 | 1 | 49,284,020 | 3.659 | 1.191 | 1,379,882 |
| Snooker 4:2:0 | x264 | 96 | 1 | 57,721,203 | 1.880 | 0.765 | 9,817,065 |


![8-bit 4:2:0 video, set 2](figures/video-420-b.svg)

## 8-bit 4:4:4 video, set 1

The three planes have equal dimensions. Source values can differ between the two sampling formats even for a shared title.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| Badminton 4:4:4 | RC4 | 96 | 1 | 59,400,849 | 5.568 | 4.485 | 0 |
| Badminton 4:4:4 | FFV1 | 96 | 1 | 63,470,971 | 1.484 | 1.749 | 4,070,122 |
| Badminton 4:4:4 | x264 | 96 | 1 | 83,061,352 | 2.654 | 0.964 | 23,660,503 |
| BasketballDrill 4:4:4 | RC4 | 96 | 1 | 70,453,740 | 4.192 | 4.747 | 0 |
| BasketballDrill 4:4:4 | FFV1 | 96 | 1 | 76,105,680 | 4.419 | 2.033 | 5,651,940 |
| BasketballDrill 4:4:4 | x264 | 96 | 1 | 101,966,406 | 2.616 | 1.107 | 31,512,666 |
| BasketballPass 4:4:4 | RC4 | 96 | 3 | 69,878,746 | 5.363 | 4.769 | 0 |
| BasketballPass 4:4:4 | FFV1 | 96 | 3 | 74,447,416 | 1.582 | 1.873 | 4,568,670 |
| BasketballPass 4:4:4 | x264 | 96 | 3 | 98,675,857 | 2.893 | 1.043 | 28,797,111 |
| BicycleDriving 4:4:4 | RC4 | 96 | 1 | 47,681,947 | 3.641 | 4.047 | 0 |
| BicycleDriving 4:4:4 | FFV1 | 96 | 1 | 51,221,292 | 1.328 | 1.520 | 3,539,345 |
| BicycleDriving 4:4:4 | x264 | 96 | 1 | 76,472,162 | 2.666 | 0.901 | 28,790,215 |
| Dancing 4:4:4 | RC4 | 96 | 1 | 73,707,773 | 4.430 | 4.725 | 0 |
| Dancing 4:4:4 | FFV1 | 96 | 1 | 83,515,646 | 4.491 | 2.160 | 9,807,873 |
| Dancing 4:4:4 | x264 | 96 | 1 | 100,509,787 | 2.824 | 1.021 | 26,802,014 |


![8-bit 4:4:4 video, set 1](figures/video-444-a.svg)

## 8-bit 4:4:4 video, set 2

The comparison uses the native 4:4:4 files. No chroma resampling was applied.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| FourPeople 4:4:4 | RC4 | 96 | 1 | 64,471,443 | 5.945 | 4.900 | 0 |
| FourPeople 4:4:4 | FFV1 | 96 | 1 | 72,996,213 | 1.617 | 1.843 | 8,524,770 |
| FourPeople 4:4:4 | x264 | 96 | 1 | 87,935,409 | 2.707 | 1.024 | 23,463,966 |
| ParkWalking 4:4:4 | RC4 | 96 | 1 | 56,746,258 | 3.771 | 4.133 | 0 |
| ParkWalking 4:4:4 | FFV1 | 96 | 1 | 63,856,975 | 1.442 | 1.678 | 7,110,717 |
| ParkWalking 4:4:4 | x264 | 96 | 1 | 84,151,072 | 2.747 | 1.028 | 27,404,814 |
| Running 4:4:4 | RC4 | 96 | 1 | 73,198,744 | 4.320 | 4.989 | 0 |
| Running 4:4:4 | FFV1 | 96 | 1 | 79,226,263 | 1.605 | 4.549 | 6,027,519 |
| Running 4:4:4 | x264 | 96 | 1 | 96,702,641 | 2.700 | 0.992 | 23,503,897 |
| ShakingHands 4:4:4 | RC4 | 96 | 1 | 68,545,388 | 4.529 | 5.260 | 0 |
| ShakingHands 4:4:4 | FFV1 | 96 | 1 | 78,932,321 | 1.616 | 1.863 | 10,386,933 |
| ShakingHands 4:4:4 | x264 | 96 | 1 | 93,412,788 | 2.668 | 1.073 | 24,867,400 |
| Snooker 4:4:4 | RC4 | 96 | 1 | 49,605,760 | 5.283 | 4.274 | 0 |
| Snooker 4:4:4 | FFV1 | 96 | 1 | 53,841,408 | 3.964 | 1.620 | 4,235,648 |
| Snooker 4:4:4 | x264 | 96 | 1 | 67,165,771 | 2.611 | 1.068 | 17,560,011 |


![8-bit 4:4:4 video, set 2](figures/video-444-b.svg)

## 10-bit 4:2:0 video

DrivingPOV and RollerCoaster use 130 frames each. MeridianShore uses 49 frames. Bear is a decoded HEVC sequence.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| DrivingPOV | RC4 | 130 | 3 | 111,533,007 | 3.755 | 3.851 | 0 |
| DrivingPOV | FFV1 | 130 | 3 | 120,829,475 | 1.441 | 1.617 | 9,296,468 |
| DrivingPOV | x264 | 130 | 3 | 111,671,296 | 1.764 | 1.157 | 138,289 |
| RollerCoaster | RC4 | 130 | 3 | 95,941,795 | 4.144 | 3.379 | 0 |
| RollerCoaster | FFV1 | 130 | 3 | 100,296,864 | 1.347 | 1.508 | 4,355,069 |
| RollerCoaster | x264 | 130 | 3 | 97,207,582 | 1.803 | 1.028 | 1,265,787 |
| MeridianShore | RC4 | 49 | 3 | 78,411,312 | 6.813 | 7.571 | 0 |
| MeridianShore | FFV1 | 49 | 3 | 81,648,200 | 3.097 | 1.475 | 3,236,888 |
| MeridianShore | x264 | 49 | 3 | 84,527,896 | 1.871 | 1.052 | 6,116,584 |
| Bear | RC4 | 82 | 3 | 31,290,949 | 2.613 | 2.334 | 0 |
| Bear | FFV1 | 82 | 3 | 39,182,268 | 0.545 | 0.664 | 7,891,319 |
| Bear | x264 | 82 | 3 | 38,383,524 | 1.042 | 0.503 | 7,092,575 |


![10-bit 4:2:0 video](figures/video-10.svg)

## 10-bit conformance inputs

These short or low-resolution HEVC conformance inputs test native ten-bit processing. Process startup can dominate the shortest timings.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| WP | RC4 | 256 | 3 | 4,800,946 | 0.365 | 0.274 | 0 |
| WP | FFV1 | 256 | 3 | 9,209,173 | 0.184 | 0.188 | 4,408,227 |
| WP | x264 | 256 | 3 | 6,007,451 | 0.545 | 0.140 | 1,206,505 |
| WPP | RC4 | 48 | 3 | 1,652,185 | 0.245 | 0.262 | 0 |
| WPP | FFV1 | 48 | 3 | 3,162,339 | 0.093 | 0.108 | 1,510,154 |
| WPP | x264 | 48 | 3 | 1,980,029 | 0.139 | 0.111 | 327,844 |
| DBLK | RC4 | 8 | 3 | 178,280 | 0.054 | 0.054 | 0 |
| DBLK | FFV1 | 8 | 3 | 217,213 | 0.053 | 0.056 | 38,933 |
| DBLK | x264 | 8 | 3 | 178,750 | 0.057 | 0.065 | 470 |


![10-bit conformance inputs](figures/test-10.svg)

## 16-bit gray volumes and depth

CT Head and MR Brain use native words throughout. All 13 Freiburg groups use a reversible sorted palette.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| CT Head | RC4 | 113 | 3 | 4,185,552 | 0.286 | 0.270 | 0 |
| CT Head | FFV1 | 113 | 3 | 4,610,425 | 0.109 | 0.112 | 424,873 |
| MR Brain | RC4 | 109 | 3 | 5,852,931 | 0.326 | 0.322 | 0 |
| MR Brain | FFV1 | 109 | 3 | 6,086,625 | 0.130 | 0.134 | 233,694 |
| Freiburg Desk | RC4 | 595 | 3 | 18,438,586 | 0.793 | 0.765 | 0 |
| Freiburg Desk | FFV1 | 595 | 3 | 39,651,468 | 0.726 | 0.696 | 21,212,882 |


![16-bit gray volumes and depth](figures/gray-16.svg)

## 16-bit independent volumes

Chest CT and CT colonography use native words. Brain MRI and breast MRI contain both native and palette groups. Each image corresponds to one slice.

| Source | Method | Frames | Runs | Bytes | Encode s | Decode s | Bytes above RC4 |
|---|---|---:|---:|---:|---:|---:|---:|
| Chest CT | RC4 | 493 | 5 | 84,445,387 | 2.389 | 2.181 | 0 |
| Chest CT | FFV1 | 493 | 5 | 95,116,686 | 1.160 | 1.193 | 10,671,299 |
| CT colonography | RC4 | 432 | 5 | 86,636,623 | 2.445 | 2.330 | 0 |
| CT colonography | FFV1 | 432 | 5 | 89,854,273 | 3.723 | 1.131 | 3,217,650 |
| Brain MRI | RC4 | 448 | 5 | 85,418,453 | 1.874 | 2.042 | 0 |
| Brain MRI | FFV1 | 448 | 5 | 87,100,530 | 1.050 | 1.095 | 1,682,077 |
| Breast MRI | RC4 | 390 | 5 | 18,636,544 | 0.571 | 0.499 | 0 |
| Breast MRI | FFV1 | 390 | 5 | 21,863,298 | 0.354 | 0.356 | 3,226,754 |


![16-bit independent volumes](figures/volume-16.svg)

## Interpretation

### Result interpretation

On DrivingPOV, RC4 saved 138,289 bytes (0.12%) against x264. On Freiburg Desk it saved 21,212,882 bytes (53.50%) against FFV1. The two comparisons involve different signals and reference methods.

For Test Video 1 the RC4 archive used 197,776,048 bytes, saving 15,393,927 against FFV1. Median RC4 encode and decode times were 8.954 and 6.459 seconds. The corresponding FFV1 results were 4.165 and 6.239 seconds. This file supplies nine groups. Each 96-frame file supplies two. The same scheduling limit permits different levels of useful parallelism.

The summed RC4 encode and decode times exceed FFV1 in each of the four input classes. The size margins and processing costs should be assessed together. The test set mixes natural video, previously compressed sequences, conformance material, depth data and scan slices. It cannot establish a universal ordering of codecs. Some titles informed development, so this is a regression and comparison set.
### Ten-bit group decisions

The storage column gives decimal storage bytes in file order. The last three columns count frames by luma mode. Mode 0 includes every opening frame. Mode 5 uses same-position reference tiles and mode 6 carries tile vectors. A temporal command can cover a small part of a frame.

| Input | Frames | Storage | Mode 0 | Mode 5 | Mode 6 |
|---|---:|---:|---:|---:|---:|
| DrivingPOV | 130 | 4 4 4 | 3 | 0 | 127 |
| RollerCoaster | 130 | 0 4 4 | 3 | 0 | 127 |
| MeridianShore | 49 | 4 4 | 2 | 0 | 47 |
| Bear | 82 | 0 0 | 2 | 2 | 78 |
| WP | 256 | 0 0 0 0 0 0 | 10 | 168 | 78 |
| WPP | 48 | 0 | 2 | 44 | 2 |
| DBLK | 8 | 0 | 1 | 4 | 3 |

DrivingPOV, RollerCoaster and MeridianShore contain all four low-bit combinations. None of the seven primary inputs qualifies for shifted-byte mode. Three additional 97-frame storage tests exercise clean, mixed and nonzero upper bits. A fourth sequence uses WP samples with the two low bits cleared. Each result is checked against its own fixture. These four files are excluded from the comparison totals.

| Storage test | Storage modes | Archive bytes | Restored |
|---|---:|---:|---:|
| Clean words | 0 0 0 | 11,583,910 | Exact |
| Mixed groups | 0 1 0 | 11,620,967 | Exact |
| High bits set | 1 1 1 | 11,694,893 | Exact |
| Shifted bytes | 2 2 2 2 2 2 | 2,835,879 | Exact |


### Grayscale coverage

A palette group contains only spatially coded indices. A native group may also contain spatial-only frames. The temporal column counts native frames using mode 2. In the second table the denominator is all pixels outside group openings, including palette continuations. Shifted pixels are those on temporal tiles with a nonzero vector.

| Series | Frames | Groups | Palette groups | Temporal frames |
|---|---:|---:|---:|---:|
| CT Head (113) | 113 | 3 | 0 | 110 |
| MR Brain (109) | 109 | 3 | 0 | 11 |
| Freiburg Desk | 595 | 13 | 13 | 0 |
| Chest CT | 493 | 11 | 0 | 482 |
| CT colonography | 432 | 9 | 0 | 423 |
| Brain MRI (448) | 448 | 10 | 5 | 235 |
| Breast MRI | 390 | 9 | 3 | 282 |


| Independent series | Temporal pixels | All non-opening pixels | Share | Shifted pixels |
|---|---:|---:|---:|---:|
| Chest CT | 105,254,912 | 126,353,408 | 83.30% | 80,482,048 |
| CT colonography | 28,805,376 | 110,886,912 | 25.98% | 23,582,464 |
| Brain MRI | 14,356,352 | 134,217,216 | 10.70% | 14,163,072 |
| Breast MRI | 28,780,800 | 76,468,224 | 37.64% | 5,367,296 |

Freiburg used only rank coding. Its results give no information about motion refinement.

## Supplemental measurements

The external measurements below are earlier, single-run reference results on the same input hashes. RC4 results use the current executable and three runs. Each JPEG XL comparison uses lossless effort 9. CT Head and MR Brain use one image per slice in a stored ZIP. Freiburg uses sorted indices and full restoration tables in both reference workflows. Packaging and rank conversion are included. The tests were run separately, so time comparisons are indicative. These references are excluded from the primary totals.

| Series | Method | Bytes | Wrapper B | Encode s | Decode s |
|---|---|---:|---:|---:|---:|
| CT Head | JPEG XL 9 | 4,283,929 | 10,418 | 12.405 | 1.046 |
| MR Brain | JPEG XL 9 | 6,047,914 | 10,050 | 15.759 | 1.017 |
| Freiburg Desk | FFV1 + ranks | 24,847,470 | 6,569 | 0.864 | 0.794 |
| Freiburg Desk | JPEG XL 9 + ranks | 18,780,975 | 8,949 | 140.428 | 4.149 |


## Method

The comparison covers **35 inputs and 5,601 frames or slices**. RC4 used fewer bytes than FFV1 on 35 of 35 files and fewer than lossless x264 on 28 of 28 video files. Each decoded sample stream matched its source in length and SHA-256. These results apply to the listed inputs, settings and executable.

### Test environment

The tests used Windows x64 on an Intel Core i9-11900K with eight physical cores and sixteen hardware threads. The command-line comparator was ffmpeg version 9.1-full_build-www.gyan.dev. The VHENG runtime uses the libraries in its own distribution.

- VHENG binary SHA-256 `edd2cabc8bdf3d87c46296e3a21feeec18d70d5d5ffb10654c7a6508f09dd17b`
- FFmpeg comparison binary SHA-256 `3ab4a9c404504ebff6662d6a48661db952f88ee7fb7d5949a711cad7a763b2cf`

Total output bytes include all archive headers, tables, packet lengths and container overhead. For a method M, saving against a reference R is 100 × (1 − bytes(M) / bytes(R)). A set uses sums of bytes across its inputs. The sample-weighted and per-file averages can be different.

### Input preparation

All timed commands read raw active planes at a declared 30 frames per second. This common rate normalizes the time base for file comparisons. It does not assert the acquisition or original playback rate. No resizing or format conversion takes place inside a timed comparison.

- **8-bit.** One 398-frame Test Video 1 sequence, extracted without display rotation, and twenty 96-frame USTC sequences covering ten titles at 4:2:0 and 4:4:4. The two representations of the same title are related observations.
- **10-bit.** DrivingPOV and RollerCoaster use all 130 frames. MeridianShore uses the first 49 frames. Bear is an HEVC decode. WP, WPP and DBLK are short or small HEVC conformance inputs. Their timings can be dominated by process launch. All seven use native `yuv420p10le`.
- **16-bit.** CT Head, MR Brain and Freiburg Desk use stored little-endian samples. The independent series add 493 chest CT, 432 CT colonography, 448 brain MRI and 390 breast MRI slices. Signed values are carried as word patterns. The codec does not apply a modality transformation.

The breast series had prior lossy processing. One differently oriented 484 × 484 image was excluded from that 448 × 448 stack before the benchmark. All upper bits present in the selected slices were retained. The brain MRI uses stored NIfTI dimension order. The CT and breast series use DICOM instance order. The verification boundary is the selected raw sequence. It excludes original container bytes, diagnostic interpretation and acquisition metadata.

### Timing and controls

The current build was exercised on 31 inputs. The four independent volumes use the preceding RC4 validation on the same executable and FFmpeg binary, with five paired runs per method. Each input has the same repetition count for all compared methods. Test Video 1, BicycleDriving 4:2:0, BasketballPass 4:4:4, all seven ten-bit inputs and the original three grayscale sequences have three runs. The remaining eighteen USTC sequences have one.

Wall time starts immediately before process launch and ends at process exit. It includes opening files, group processing and writing the result. Raw preparation, hashing, comparison with the reference and archive parsing are outside the interval. Encode and decode medians are computed independently. For three-run inputs the method order rotates. No encoder runs concurrently with its comparator. OS caching and scheduling can affect the times. A single observation has no estimate of timing variation.

The set contains 202 timed round trips across 98 input and method combinations. The four additional RC4 storage checks are reported separately. Repeated complete output sizes and hashes matched within each method and input. Every method’s reconstructed raw length and digest were checked against its input. The group parser accounted for 125 groups in the 35 primary RC4 archives.

### Command templates

Use one raw input and unused output paths in PowerShell. Adjust the dimensions and pixel format consistently for every command. The reference runner used FFmpeg with `-nostdin -v error -n -xerror`. A leading plus on the pixel format prevents silent conversion. The strict reference keyframe interval is 48.

~~~powershell
$size = '1280x720'
$fmt = 'yuv420p10le'
$src = '.\sample.yuv'
.\VHENG.exe --compress $src sample.vheng $size $fmt 30
.\VHENG.exe --decompress sample.vheng rc4.yuv
$raw = @('-nostdin','-v','error','-n','-xerror','-f','rawvideo',
         '-pixel_format',$fmt,'-video_size',$size,'-framerate','30',
         '-i',$src,'-map','0:v:0','-map_metadata','-1')
$tail = @('-pix_fmt',"+$fmt",'-fps_mode','passthrough',
          '-fflags','+bitexact','-flags:v','+bitexact')
ffmpeg @raw -c:v ffv1 -level 3 -coder range_tab -context 1 -g 48 -slices 4 -slicecrc 0 @tail ffv1.mkv
ffmpeg @raw -c:v libx264 -preset medium -qp 0 -g 48 -sc_threshold 0 @tail x264.mkv
~~~

Omit x264 for `gray16le`. Restore each Matroska output using the same format. Substitute the corresponding archive name for the second comparison.

~~~powershell
ffmpeg -nostdin -v error -n -xerror -i ffv1.mkv -map 0:v:0 -fps_mode passthrough -c:v rawvideo -pix_fmt "+$fmt" -f rawvideo ffv1.yuv
Get-FileHash $src, .\rc4.yuv, .\ffv1.yuv -Algorithm SHA256
~~~

The test harness also checks packet count, decoded layout and the reference keyframe list on the video runs. For 130 frames the expected opening indices are 0, 48 and 96. The FFV1 comparison is single pass. FFV1 and x264 use Matroska. The comparison measures these configurations only.

### Measurement records

Files are relative to `evidence/`. The primary comparisons use 35 source identifiers. Filter `lane` to exclude `storage` in the summary. A source identifier plus method and run number uniquely identifies a timing.

| File | Contents |
|---|---|
| `inputs.csv` | Layout, source description, available source identifiers and raw hash. |
| `summary.csv` | File bytes, median, minimum and maximum seconds for encode and decode, binary and archive digests. |
| `runs.csv` | Individual timings, source and restored hashes, archive hashes and method identifiers. |
| `groups.csv` | Group starts, counts, storage flags, palette decisions and extents, including each eight-byte length. |
| `frames.csv` | Per-frame command mode, role costs and frame bytes. Frame and group numbers start at zero. |
| `packets.csv` | File-wide byte accounting. Empty roles have zero cost. |
| `scan-sources.csv` and `scan-coverage.csv` | Independent volume provenance and measured temporal coverage. |
| `external-reference.csv` and `external-ranks.json` | Separately timed reference observations and rank conversion records. |
| `comparison.json` | Chart inputs, method summaries, group decisions and byte totals. |

A byte audit must reconcile both the aggregate packet roles and the group extents with the same archive length. Sum frame bytes and group headers, then add 31 bytes and the encoded pixel format name length. The per-frame header column excludes group prefixes. The file-wide header column includes those prefixes and the file header.

### Sources and scope

The USTC raw inputs and Test Video 1 were supplied locally. The data files themselves are outside this distribution. Source identifiers and digests distinguish similarly named inputs. Use the following source records together with `inputs.csv`.

- Video test sequences include [DrivingPOV](https://media.xiph.org/video/aomctc/test_set/a3_720p/DrivingPOV_1280x720p_5994_10bit_420.y4m), [RollerCoaster](https://media.xiph.org/video/aomctc/test_set/a3_720p/RollerCoaster_1280x720p_5994_10bit_420.y4m), [MeridianShore](https://media.xiph.org/video/aomctc/test_set/hdr2_2k/MeridianShore_1920x1080_5994_hdr10.y4m), [Bear](https://chromium.googlesource.com/chromium/src/+/main/media/test/data/bear-1280x720-hevc-10bit-no-audio.mp4).
- The FFmpeg HEVC conformance cases are [WP](https://fate-suite.ffmpeg.org/hevc-conformance/WP_A_MAIN10_Toshiba_3.bit), [WPP](https://fate-suite.ffmpeg.org/hevc-conformance/WPP_A_ericsson_MAIN10_2.bit), [DBLK](https://fate-suite.ffmpeg.org/hevc-conformance/DBLK_A_MAIN10_VIXS_3.bit).
- The two short volumes are [Stanford volume data](https://graphics.stanford.edu/data/voldata/). Depth samples come from [TUM RGB-D Freiburg 1 desk](https://cvg.cit.tum.de/data/datasets/rgbd-dataset/download).
- Chest CT uses [LIDC-IDRI 0826](https://doi.org/10.7937/K9/TCIA.2015.LO9QL9SX).
- CT colonography uses [ACRIN 6664](https://doi.org/10.7937/K9/TCIA.2015.NWTESAY1).
- Brain MRI uses [OpenNeuro ds003563](https://doi.org/10.18112/openneuro.ds003563.v1.0.1).
- Breast MRI uses [EA1141](https://doi.org/10.7937/2BAS-HR33).
