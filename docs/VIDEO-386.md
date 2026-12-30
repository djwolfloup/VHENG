# Longer colour sequences

These seven non-8K colour inputs each contain at least 386 frames. They are already included in the main report.

| Codec | MB | Encode s | Decode s | Decode CPU s |
|---|---:|---:|---:|---:|
| VHENG RC8 | 3,874.459 | 43.679 | 18.209 | 210.578 |
| VHENG RC7 | 3,844.419 | 67.290 | 39.436 | 471.406 |
| FFV1 Fast-32 | 3,930.325 | 23.021 | 24.370 | 360.391 |
| x264 ultrafast | 5,001.952 | 7.597 | 8.849 | 117.688 |
| x264 placebo | 4,132.867 | 822.836 | 41.567 | 304.953 |

| Input | Frames | RC8 MB | RC8 decode s | FFV1 decode s | Ultrafast decode s |
|---|---:|---:|---:|---:|---:|
| Beauty | 600 | 788.43 | 3.169 | 4.483 | 1.460 |
| Bosphorus | 600 | 499.64 | 2.602 | 3.298 | 1.266 |
| HoneyBee | 600 | 658.98 | 2.991 | 4.016 | 1.439 |
| Jockey | 600 | 611.29 | 2.745 | 3.705 | 1.368 |
| ReadySteadyGo | 600 | 564.00 | 2.675 | 3.633 | 1.325 |
| TV1 | 398 | 203.40 | 1.337 | 1.785 | 0.692 |
| YachtRide | 600 | 548.72 | 2.690 | 3.451 | 1.300 |

[Per-title data](VIDEO-386.csv) · [Methods](BENCHMARKS.md)
