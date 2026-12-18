# Format 50 measurement records

This directory contains 495 observations. The earlier 49-input suite comprises 147 VHENG trials on the same executable and 294 frozen comparisons. UVG adds 54 new trials. The shared keys are input name, codec and run. Use the raw SHA-256 to check that two inputs contain the same ordered samples. Times are elapsed seconds. Byte counts are decimal integers.

| File | Contents |
|---|---|
| [inputs.csv](inputs.csv) | 55 inputs, dimensions, layout, test frame rate, raw hash and provenance |
| [runs.csv](runs.csv) | One row per trial. Source and restored refer to raw SHA-256. Archive and tool refer to file SHA-256. Blank times of initiation or tool hashes indicate fields absent from historical records. |
| [summary.csv](summary.csv) | 165 three-run summaries. Encode and decode are separate medians, with minimum and maximum. Ratio divides raw bytes by archive bytes. |
| [comparisons.csv](comparisons.csv) | 110 pairwise comparisons. Positive saved bytes favor VHENG. Time multiples divide VHENG seconds by reference seconds. |
| [totals.csv](totals.csv) | Collection sums, earlier 49 and combined totals. Scopes overlap. |
| [packets.csv](packets.csv) | Six complete UVG archive decompositions, with frame-command counts |
| [groups.csv](groups.csv) | UVG zero-based group number, offset of length word, first frame, population, full extent including length and metadata mode |
| [frames.csv](frames.csv) | UVG packet bytes by zero-based frame. Frame overhead excludes file and group prefixes. Add 38 file bytes and ten bytes per group to the frame sums. |
| [formats.csv](formats.csv) | Names and signatures reported by this executable |
| [vheng-yuv.json](vheng-yuv.json) | Six raw-layout entries for the UVG input folder |
| [environment.txt](environment.txt) | Tool hashes, operating system and FFmpeg configuration |

Main 8-bit 4:2:2 conversions used FFmpeg `scale=iw:ih:flags=area+accurate_rnd:out_h_chr_pos=128,format=yuv422p` on the corresponding 4:4:4 sources. The two 8-bit pilots used bilinear scaling with accurate rounding and bitexact flags. The 10-bit 4:2:2 copies used that bilinear rule on the first 96 frames of the corresponding 4:2:0 sources. Each conversion precedes timing. Losslessness starts at the converted file.

CThead and MRbrain are the smaller Stanford inputs. MR-Brain is the separate 448-slice volume. No external rank conversion is included. JPEG XL archive hashes can differ due to ZIP timestamps. The records preserve each actual hash. The benchmark does not claim coverage of all 251 input formats.

Run `python verify.py` from this directory to check file manifests, trial counts, recorded hashes, median timings and archive composition against the tables. This check does not reread video files. See the [benchmark protocol](../BENCHMARKS.md).

**UVG source.** A. Mercat, M. Viitanen and J. Vanne, [UVG dataset: 50/120fps 4K sequences for video codec analysis and development](https://doi.org/10.1145/3339825.3394937), ACM MMSys, 2020. These runs use the [Ultra Video Group 1080p downloads](https://ultravideo.fi/dataset.html). The provider lists [CC BY-NC 3.0](https://creativecommons.org/licenses/by-nc/3.0/). The listed ReadySetGo sequence has the local filename stem ReadySteadyGo. This package includes measurements and source hashes. Obtain the footage from the provider.

