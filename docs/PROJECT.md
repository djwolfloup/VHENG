# VHENG release summary

Format 50 RC4 · C++20 · Windows x64

## Engineering scope

VHENG compresses the reconstructed sample arrays of video and single-channel image sequences. It combines FFmpeg ingest, integer prediction, tile motion, reversible rank mapping, adaptive range coding and ordered parallel reconstruction. It outputs raw active plane bytes. Container preservation and clinical image management are outside its scope.

## Development method

The project used AI-assisted implementation and analysis with human selection of the design constraints, comparison inputs and acceptance criteria. The recurring tests were complete archive size, equality of the decoded sample stream, and measured cost on both sides of the codec.

Experiments separated prediction from entropy coding. A predictor changes the errors, while a probability change can make the same errors less expensive to store. Replaying recorded decisions isolated those effects. Final decisions used complete encodes, including motion, tile maps, palettes, packet lengths and metadata. The technical manual records the production rules and source locations.

## Measured result

The comparison covers **35 inputs and 5,601 frames or slices**. RC4 used fewer bytes than FFV1 on 35 of 35 files and fewer than lossless x264 on 28 of 28 video files. Each decoded sample stream matched its source in length and SHA-256. These results apply to the listed inputs, settings and executable.

Across the 35 inputs RC4 used 2,040,490,968 bytes and FFV1 used 2,226,921,326 bytes. Across the 28 shared video inputs RC4 used 1,736,876,892 bytes and lossless x264 used 2,131,768,524 bytes. No x264 comparison was made for 16-bit grayscale. These comparisons use different denominators.

| Input class | Files | RC4 bytes | FFV1 bytes | Saving | x264 bytes | Saving |
|---|---:|---:|---:|---:|---:|---:|
| 8-bit 4:2:0 | 11 | 779,377,770 | 830,478,304 | 6.15% | 901,758,751 | 13.57% |
| 8-bit 4:4:4 | 10 | 633,690,648 | 697,614,185 | 9.16% | 890,053,245 | 28.80% |
| 10-bit 4:2:0 | 7 | 323,808,474 | 354,545,532 | 8.67% | 339,956,528 | 4.75% |
| 16-bit gray | 7 | 303,614,076 | 344,283,305 | 11.81% | — | — |



| Input class | RC4 E / D | FFV1 E / D | x264 E / D |
|---|---:|---:|---:|
| 8-bit 4:2:0 | 52.72 / 51.55 | 28.91 / 19.79 | 26.31 / 9.79 |
| 8-bit 4:4:4 | 47.04 / 46.33 | 23.55 / 20.89 | 27.08 / 10.22 |
| 10-bit 4:2:0 | 17.99 / 17.72 | 6.76 / 5.62 | 7.22 / 4.06 |
| 16-bit gray | 8.68 / 8.41 | 7.25 / 4.72 | — |


E and D are summed encode and decode seconds using one representative observation per input, the median when repeated. The size advantage came with higher aggregate processing times than the listed comparators. A few titles informed development. The results describe a test set, with no claim of universal superiority.

## Reproduction

The [operating guide](BEGINNERS-GUIDE.md) contains a 49-frame round trip. The [technical manual](TECHNICAL-MANUAL.md) describes format revisions, build instructions, test method and results. The [benchmark record](BENCHMARKS.md) and [individual measurements](evidence/runs.csv) distinguish the primary matched tests from supplemental, earlier reference observations.
