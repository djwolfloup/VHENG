# VHENG · Benchmark record

**[8K addendum](https://djwolfloup.github.io/VHENG/8K.html)** · Test Videos 2 and 3, three trials per codec. Across 5,742 frames, VHENG produced 61,303,267,617 bytes. Its combined size was 10.79% smaller than FFV1 and 5.94% smaller than lossless x264. All 18 reconstructions matched. The original 55-input totals below are unchanged.

**Format 50 · Windows x64 · User build F829E00B · 18 December 2026**

Executable SHA-256 `f829e00b6ae3efff4d00172483fbde3c5ae6c87cdb1bbb00f378503635adbd66`

## Contents

- [1. Complete comparison](#1-complete-comparison)
- [2. UVG 1080p](#2-uvg-1080p)
- [3. UVG archive structure](#3-uvg-archive-structure)
- [4. Earlier 49 inputs](#4-earlier-49-inputs)
- [5. Protocol and reproduction](#5-protocol-and-reproduction)

## 1. Complete comparison


| Reference | Smaller files | VHENG bytes | Reference bytes | Saved |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |


| Reference | VHENG encode | Ref. encode | VHENG decode | Ref. decode |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 212.526 | 123.020 | 227.094 | 123.747 |
| x264 | 204.842 | 188.792 | 219.082 | 67.222 |
| JPEG XL 9 | 7.683 | 600.421 | 8.012 | 31.423 |

Times are sums of per-input medians in seconds. Each row uses only the inputs tested with that reference. Smaller files counts strict VHENG wins. Savings use total reference bytes as the denominator.

The comparison uses calibrated settings and locally measured processes. It does not measure camera capture, original-container reconstruction or simultaneous multi-file workloads. The AVX paths use the same file grammar. No CPU utilization or per-stage instrumentation was enabled. Differences between 96- and 600-frame inputs can reflect both content and parallelism.

### By collection


| Collection | Ref. | Smaller | Saved | Encode × | Decode × |
| --- | --- | ---: | ---: | ---: | ---: |
| 10-bit 420 | FFV1 | 7/7 | 8.67% | 1.95 | 2.72 |
| 10-bit 420 | x264 | 7/7 | 4.75% | 1.82 | 3.77 |
| 10-bit 422 | FFV1 | 2/2 | 8.36% | 2.16 | 2.14 |
| 10-bit 422 | x264 | 2/2 | 9.38% | 1.57 | 2.96 |
| 16-bit grayscale | FFV1 | 7/7 | 12.24% | 1.06 | 1.70 |
| 16-bit grayscale | JPEG XL 9 | 5/7 | 2.70% | 0.01 | 0.25 |
| 8-bit 420 | FFV1 | 11/11 | 6.15% | 2.62 | 2.23 |
| 8-bit 420 | x264 | 11/11 | 13.57% | 1.54 | 4.51 |
| 8-bit 422 | FFV1 | 10/10 | 6.80% | 2.63 | 2.56 |
| 8-bit 422 | x264 | 10/10 | 20.04% | 1.54 | 4.51 |
| 8-bit 422 pilot | FFV1 | 2/2 | 7.61% | 2.60 | 2.68 |
| 8-bit 422 pilot | x264 | 2/2 | 18.37% | 1.57 | 4.47 |
| 8-bit 444 | FFV1 | 10/10 | 9.16% | 2.28 | 2.25 |
| 8-bit 444 | x264 | 10/10 | 28.80% | 1.33 | 3.99 |
| UVG 1080p | FFV1 | 6/6 | 1.24% | 1.16 | 1.20 |
| UVG 1080p | x264 | 6/6 | 7.71% | 0.71 | 2.13 |

Time multiples divide VHENG elapsed seconds by the reference time. A value below 1 means VHENG took less time.

## 2. UVG 1080p

Compared with FFV1, VHENG used 1.24% fewer bytes, took 16.4% more time to encode and took 19.9% more time to decode. Compared with x264, VHENG used 7.71% fewer bytes, took 29.4% less time to encode and took 112.9% more time to decode.


| Codec | Total bytes | Encode (fps) | Decode (fps) |
| --- | ---: | ---: | ---: |
| VHENG | 3,651,429,522 | 51.37 | 55.58 |
| FFV1 | 3,697,372,784 | 59.82 | 66.64 |
| x264 | 3,956,561,238 | 36.29 | 118.35 |

Throughput divides 3,600 frames by the sum of the six median times. The source rate of 120 fps describes playback. The benchmark processes files as fast as each program permits.

### Per-input results


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| Beauty | VHENG | 784,524,735 | 12.760 | 12.594 |
| Beauty | FFV1 | 790,912,768 | 10.893 | 10.876 |
| Beauty | x264 | 837,947,412 | 21.312 | 4.656 |
| Bosphorus | VHENG | 500,112,630 | 11.710 | 9.727 |
| Bosphorus | FFV1 | 509,297,986 | 9.974 | 7.692 |
| Bosphorus | x264 | 545,456,922 | 14.183 | 5.827 |
| HoneyBee | VHENG | 660,200,268 | 11.746 | 11.348 |
| HoneyBee | FFV1 | 671,531,929 | 9.056 | 9.293 |
| HoneyBee | x264 | 704,155,980 | 16.985 | 3.972 |
| Jockey | VHENG | 606,149,462 | 10.553 | 10.540 |
| Jockey | FFV1 | 608,234,769 | 8.396 | 8.817 |
| Jockey | x264 | 661,933,373 | 17.992 | 3.625 |
| ReadySteadyGo | VHENG | 557,952,748 | 11.791 | 10.438 |
| ReadySteadyGo | FFV1 | 572,632,864 | 11.189 | 8.968 |
| ReadySteadyGo | x264 | 589,998,047 | 13.420 | 5.989 |
| YachtRide | VHENG | 542,489,679 | 11.514 | 10.122 |
| YachtRide | FFV1 | 544,762,468 | 10.670 | 8.374 |
| YachtRide | x264 | 617,069,504 | 15.311 | 6.350 |

## 3. UVG archive structure

The charts use the first verified archive for each UVG input. Its two repeats have the same SHA-256. Y zero packets encode whether the first-plane prediction matched. Y error packets specify the magnitude and, when necessary, the direction of a miss. Cb and Cr include both packet types. Other bytes cover vector fields, maps, metadata, lengths and headers.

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

## 4. Earlier 49 inputs


| Reference | Smaller files | VHENG bytes | Reference bytes | Saved |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 49/49 | 2,959,798,344 | 3,219,242,847 | 8.06% |
| x264 | 42/42 | 2,657,644,029 | 3,254,594,182 | 18.34% |
| JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |


| Reference | VHENG encode | Ref. encode | VHENG decode | Ref. decode |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 142.452 | 62.843 | 162.324 | 69.728 |
| x264 | 134.769 | 89.591 | 154.312 | 36.804 |
| JPEG XL 9 | 7.683 | 600.421 | 8.012 | 31.423 |

Times are sums of per-input medians in seconds. Each row uses only the inputs tested with that reference. Smaller files counts strict VHENG wins. Savings use total reference bytes as the denominator.

### 10-bit 420


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| Bear | VHENG | 31,290,949 | 1.833 | 1.953 |
| Bear | FFV1 | 39,182,268 | 0.545 | 0.664 |
| Bear | x264 | 38,383,524 | 1.042 | 0.503 |
| DBLK | VHENG | 178,280 | 0.049 | 0.049 |
| DBLK | FFV1 | 217,213 | 0.053 | 0.056 |
| DBLK | x264 | 178,750 | 0.057 | 0.065 |
| DrivingPOV | VHENG | 111,533,007 | 2.987 | 3.361 |
| DrivingPOV | FFV1 | 120,829,475 | 1.441 | 1.617 |
| DrivingPOV | x264 | 111,671,296 | 1.764 | 1.157 |
| MeridianShore | VHENG | 78,411,312 | 5.262 | 6.564 |
| MeridianShore | FFV1 | 81,648,200 | 3.097 | 1.475 |
| MeridianShore | x264 | 84,527,896 | 1.871 | 1.052 |
| RollerCoaster | VHENG | 95,941,795 | 2.527 | 2.896 |
| RollerCoaster | FFV1 | 100,296,864 | 1.347 | 1.508 |
| RollerCoaster | x264 | 97,207,582 | 1.803 | 1.028 |
| WP | VHENG | 4,800,946 | 0.282 | 0.228 |
| WP | FFV1 | 9,209,173 | 0.184 | 0.188 |
| WP | x264 | 6,007,451 | 0.545 | 0.140 |
| WPP | VHENG | 1,652,185 | 0.210 | 0.227 |
| WPP | FFV1 | 3,162,339 | 0.093 | 0.108 |
| WPP | x264 | 1,980,029 | 0.139 | 0.111 |

### 10-bit 422


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| DrivingPOV422 | VHENG | 91,995,312 | 2.876 | 3.369 |
| DrivingPOV422 | FFV1 | 101,744,924 | 1.295 | 1.517 |
| DrivingPOV422 | x264 | 102,026,540 | 1.750 | 1.139 |
| RollerCoaster422 | VHENG | 79,902,717 | 2.481 | 2.908 |
| RollerCoaster422 | FFV1 | 85,838,124 | 1.188 | 1.415 |
| RollerCoaster422 | x264 | 87,660,629 | 1.665 | 0.984 |

### 16-bit grayscale


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| CT-Colon | VHENG | 86,636,623 | 2.066 | 2.171 |
| CT-Colon | FFV1 | 89,854,273 | 1.102 | 1.137 |
| CT-Colon | JPEG XL 9 | 85,027,859 | 106.312 | 5.854 |
| CT-Lung | VHENG | 84,146,672 | 1.848 | 2.026 |
| CT-Lung | FFV1 | 95,116,686 | 3.810 | 1.193 |
| CT-Lung | JPEG XL 9 | 91,107,870 | 156.804 | 6.141 |
| CThead | VHENG | 4,185,552 | 0.250 | 0.250 |
| CThead | FFV1 | 4,610,425 | 0.109 | 0.112 |
| CThead | JPEG XL 9 | 4,283,929 | 12.405 | 1.046 |
| Freiburg | VHENG | 18,438,586 | 0.757 | 0.780 |
| Freiburg | FFV1 | 39,651,468 | 0.726 | 0.696 |
| Freiburg | JPEG XL 9 | 18,951,151 | 144.060 | 6.547 |
| MR-Brain | VHENG | 85,193,476 | 2.043 | 1.990 |
| MR-Brain | FFV1 | 87,100,530 | 1.050 | 1.095 |
| MR-Brain | JPEG XL 9 | 84,474,149 | 117.257 | 5.962 |
| MR-Breast | VHENG | 17,746,137 | 0.449 | 0.501 |
| MR-Breast | FFV1 | 21,863,298 | 0.354 | 0.356 |
| MR-Breast | JPEG XL 9 | 20,657,334 | 47.824 | 4.856 |
| MRbrain | VHENG | 5,807,269 | 0.270 | 0.295 |
| MRbrain | FFV1 | 6,086,625 | 0.130 | 0.134 |
| MRbrain | JPEG XL 9 | 6,047,914 | 15.759 | 1.017 |

### 8-bit 420


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| Badminton420 | VHENG | 56,659,821 | 3.593 | 3.802 |
| Badminton420 | FFV1 | 57,723,786 | 1.069 | 1.316 |
| Badminton420 | x264 | 67,482,226 | 2.000 | 0.811 |
| BasketballDrill420 | VHENG | 63,868,494 | 3.419 | 3.864 |
| BasketballDrill420 | FFV1 | 66,415,377 | 1.231 | 1.520 |
| BasketballDrill420 | x264 | 75,011,146 | 2.010 | 0.879 |
| BasketballPass420 | VHENG | 65,355,815 | 3.258 | 3.962 |
| BasketballPass420 | FFV1 | 66,500,882 | 1.231 | 1.406 |
| BasketballPass420 | x264 | 75,929,042 | 2.050 | 0.862 |
| BicycleDriving420 | VHENG | 44,092,338 | 2.932 | 3.347 |
| BicycleDriving420 | FFV1 | 44,819,920 | 0.922 | 1.029 |
| BicycleDriving420 | x264 | 59,940,000 | 2.117 | 0.709 |
| Dancing420 | VHENG | 61,679,832 | 3.580 | 3.869 |
| Dancing420 | FFV1 | 68,620,764 | 1.212 | 1.471 |
| Dancing420 | x264 | 72,883,694 | 2.073 | 0.835 |
| FourPeople420 | VHENG | 59,537,620 | 3.590 | 3.971 |
| FourPeople420 | FFV1 | 65,922,106 | 1.162 | 1.397 |
| FourPeople420 | x264 | 69,781,978 | 2.002 | 0.793 |
| ParkWalking420 | VHENG | 50,463,145 | 3.006 | 3.558 |
| ParkWalking420 | FFV1 | 54,694,207 | 1.055 | 1.276 |
| ParkWalking420 | x264 | 62,571,867 | 1.914 | 0.836 |
| Running420 | VHENG | 66,675,012 | 3.344 | 4.331 |
| Running420 | FFV1 | 69,899,900 | 1.185 | 1.457 |
| Running420 | x264 | 74,829,263 | 1.997 | 0.865 |
| ShakingHands420 | VHENG | 65,365,507 | 3.545 | 4.480 |
| ShakingHands420 | FFV1 | 73,427,367 | 1.211 | 1.466 |
| ShakingHands420 | x264 | 74,872,741 | 1.922 | 0.935 |
| Snooker420 | VHENG | 47,904,138 | 3.481 | 3.700 |
| Snooker420 | FFV1 | 49,284,020 | 0.982 | 1.191 |
| Snooker420 | x264 | 57,721,203 | 1.880 | 0.765 |
| TV1 | VHENG | 197,776,048 | 6.726 | 5.286 |
| TV1 | FFV1 | 213,169,975 | 4.165 | 6.239 |
| TV1 | x264 | 210,735,591 | 6.387 | 1.508 |

### 8-bit 422


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| Badminton422 | VHENG | 58,613,529 | 3.252 | 3.843 |
| Badminton422 | FFV1 | 60,721,261 | 1.222 | 1.441 |
| Badminton422 | x264 | 73,884,343 | 2.131 | 0.823 |
| BasketballDrill422 | VHENG | 67,689,279 | 3.572 | 3.898 |
| BasketballDrill422 | FFV1 | 71,272,064 | 1.404 | 1.704 |
| BasketballDrill422 | x264 | 87,165,296 | 2.208 | 0.944 |
| BasketballPass422 | VHENG | 68,057,921 | 3.278 | 4.051 |
| BasketballPass422 | FFV1 | 70,482,335 | 1.313 | 1.573 |
| BasketballPass422 | x264 | 84,903,009 | 2.211 | 0.905 |
| BicycleDriving422 | VHENG | 47,090,830 | 2.785 | 3.507 |
| BicycleDriving422 | FFV1 | 48,933,767 | 1.034 | 1.256 |
| BicycleDriving422 | x264 | 66,795,074 | 2.322 | 0.799 |
| Dancing422 | VHENG | 68,188,700 | 3.676 | 3.950 |
| Dancing422 | FFV1 | 75,931,068 | 1.461 | 1.845 |
| Dancing422 | x264 | 83,079,951 | 2.336 | 0.907 |
| FourPeople422 | VHENG | 62,649,775 | 3.736 | 4.086 |
| FourPeople422 | FFV1 | 69,354,236 | 1.332 | 1.594 |
| FourPeople422 | x264 | 76,472,679 | 2.205 | 0.874 |
| ParkWalking422 | VHENG | 54,219,009 | 3.113 | 3.671 |
| ParkWalking422 | FFV1 | 59,447,776 | 1.245 | 1.435 |
| ParkWalking422 | x264 | 70,677,804 | 2.210 | 0.855 |
| Running422 | VHENG | 70,488,835 | 3.658 | 4.324 |
| Running422 | FFV1 | 74,531,168 | 1.367 | 1.635 |
| Running422 | x264 | 82,535,933 | 2.187 | 0.905 |
| ShakingHands422 | VHENG | 67,576,857 | 3.658 | 4.534 |
| ShakingHands422 | FFV1 | 76,358,649 | 1.409 | 1.667 |
| ShakingHands422 | x264 | 80,867,238 | 2.145 | 0.993 |
| Snooker422 | VHENG | 49,177,488 | 3.271 | 3.741 |
| Snooker422 | FFV1 | 51,467,503 | 1.136 | 1.348 |
| Snooker422 | x264 | 61,239,498 | 2.066 | 0.784 |

### 8-bit 422 pilot


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| BasketballPass422pilot | VHENG | 67,695,596 | 3.406 | 4.018 |
| BasketballPass422pilot | FFV1 | 70,063,301 | 1.316 | 1.575 |
| BasketballPass422pilot | x264 | 84,736,023 | 2.293 | 0.918 |
| ShakingHands422pilot | VHENG | 67,421,289 | 3.596 | 4.544 |
| ShakingHands422pilot | FFV1 | 76,175,345 | 1.376 | 1.623 |
| ShakingHands422pilot | x264 | 80,781,641 | 2.176 | 0.997 |

### 8-bit 444


| Input | Codec | Bytes | Encode (s) | Decode (s) |
| --- | --- | ---: | ---: | ---: |
| Badminton444 | VHENG | 59,400,849 | 3.595 | 3.941 |
| Badminton444 | FFV1 | 63,470,971 | 1.480 | 1.682 |
| Badminton444 | x264 | 83,061,352 | 2.533 | 0.964 |
| BasketballDrill444 | VHENG | 70,453,740 | 3.521 | 4.055 |
| BasketballDrill444 | FFV1 | 76,105,680 | 1.687 | 2.001 |
| BasketballDrill444 | x264 | 101,966,406 | 2.646 | 1.113 |
| BasketballPass444 | VHENG | 69,878,746 | 3.511 | 4.099 |
| BasketballPass444 | FFV1 | 74,447,416 | 1.582 | 1.873 |
| BasketballPass444 | x264 | 98,675,857 | 2.893 | 1.043 |
| BicycleDriving444 | VHENG | 47,681,947 | 3.081 | 3.640 |
| BicycleDriving444 | FFV1 | 51,221,292 | 1.260 | 1.520 |
| BicycleDriving444 | x264 | 76,472,162 | 2.513 | 0.899 |
| Dancing444 | VHENG | 73,707,773 | 3.742 | 4.067 |
| Dancing444 | FFV1 | 83,515,646 | 1.747 | 2.070 |
| Dancing444 | x264 | 100,509,787 | 2.656 | 1.021 |
| FourPeople444 | VHENG | 64,471,443 | 3.649 | 4.142 |
| FourPeople444 | FFV1 | 72,996,213 | 1.574 | 1.847 |
| FourPeople444 | x264 | 87,935,409 | 2.536 | 1.024 |
| ParkWalking444 | VHENG | 56,746,258 | 3.054 | 3.702 |
| ParkWalking444 | FFV1 | 63,856,975 | 1.442 | 1.695 |
| ParkWalking444 | x264 | 84,151,072 | 2.608 | 1.028 |
| Running444 | VHENG | 73,198,744 | 3.562 | 4.362 |
| Running444 | FFV1 | 79,226,263 | 1.605 | 1.895 |
| Running444 | x264 | 96,702,641 | 2.700 | 1.011 |
| ShakingHands444 | VHENG | 68,545,388 | 3.743 | 4.624 |
| ShakingHands444 | FFV1 | 78,932,321 | 1.595 | 1.864 |
| ShakingHands444 | x264 | 93,412,788 | 2.668 | 1.115 |
| Snooker444 | VHENG | 49,605,760 | 3.330 | 3.786 |
| Snooker444 | FFV1 | 53,841,408 | 1.310 | 1.546 |
| Snooker444 | x264 | 67,165,771 | 2.364 | 0.904 |

## 5. Protocol and reproduction

### Timing and verification

The six UVG inputs each contain 600 progressive 1920 × 1080 frames in planar yuv420p at 120 fps. One frame occupies 3,110,400 bytes. Each source has 1,866,240,000 bytes and represents five seconds of video. All three encoders received that same file at the source rate. Each VHENG file contains thirteen groups, with 24 frames in the last group. FFprobe checked the corresponding frame counts, dimensions, codec, format and keyframe positions in the two Matroska files.

The benchmark ran on Windows x64 with an Intel Core i9-11900K, eight physical cores and sixteen logical processors. One codec ran at a time. Across three UVG rounds, the starting input advanced by two positions and each codec took each position in the order once per input. The driver hashed the source before encoding. Each timing covers a complete child process including startup and disk I/O. Hashing, inspection and temporary-file cleanup were outside the timed calls. Standard output was redirected. The executable had developer instrumentation disabled.

Every new decode had to reproduce the original byte count and SHA-256. Repeated video archives had to match in SHA-256 as well. ZIP timestamps can vary across JPEG XL runs. Their stored sizes and restored samples were checked. Archive bytes include the container, lengths and all signaling. Times use the median of three encodes and, separately, three decodes for each input and codec. Sum those medians for collection totals. Divide total bytes saved by total reference bytes for a weighted size saving. Timing ratios divide VHENG seconds by reference seconds.

### Comparison settings

The external executable was FFmpeg 9.1 full build. FFV1 used level 3, `range_tab`, context 1, four slices, GOP 48 and slice CRC disabled. H.264 used libx264, medium preset, QP 0, GOP 48 and scene-cut detection disabled. Both preserved the source pixel format and used bitexact Matroska output. The grayscale comparison used lossless libjxl distance 0 and effort 9, one image per slice in an uncompressed ZIP. JPEG XL timings include bundling or extraction. Its overhead is 92 bytes per image plus 22 bytes per ZIP. The VHENG input DLLs and the external comparison executable are distinct dependencies.

### Scope of the figures

The earlier 49-input collection uses the same installed VHENG executable and a fixed 30 fps raw-input convention. The six UVG inputs form a separate 120 fps series. The earlier reference times span more than one session. Interpreting small differences requires the individual measurements. The earlier and UVG rows use three observations per method. Four earlier scans had two additional FFV1 runs each. Their original first three trials form the baseline.

The 55 inputs include different versions of the same content. They represent test files rather than 55 independent scenes. The combined byte totals give more weight to larger files. Some earlier inputs informed codec design. The results apply to this build, material and settings. They do not establish a universal codec ranking or a speedup attributable to any single optimization.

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

