# VHENG Format 50 RC6 measurement records

The main set contains 495 full round trips. RC6 contributes 165 new measurements. The remaining 330 come from the fixed reference sets for FFV1, x264 lossless and JPEG XL effort 9. Two 8K inputs add six RC6 and twelve reference records outside the main tables. All source identities and comparisons use the SHA-256 of the native samples. The two-input release checks in the verification directory have a separate purpose and do not enter these counts.

| File | Contents |
|---|---|
| [inputs.csv](inputs.csv) | 55 inputs, dimensions, layout, test frame rate, raw hash and provenance |
| [runs.csv](runs.csv) | One row per trial. Source and restored refer to raw SHA-256. Archive and tool refer to file SHA-256. Blank times of initiation or tool hashes indicate fields absent from historical records. |
| [summary.csv](summary.csv) | 165 three-run summaries. Encode and decode are separate medians, with minimum and maximum. Ratio divides raw bytes by archive bytes. |
| [comparisons.csv](comparisons.csv) | 110 pairwise comparisons. Positive saved bytes favor VHENG. Time multiples divide VHENG seconds by reference seconds. |
| [totals.csv](totals.csv) | Sizes only. Main excludes both 8K files. Video and Grayscale are subsets. Collection rows overlap the scope rows. |
| [timings.csv](timings.csv) | Timing groups for matched pairs. Columns ending in `_s` give sums of per-file medians, `_mean_s` gives seconds per file, and `_fps` divides total frames by summed seconds. |
| [comparison.json](comparison.json) | Main results by input and codec, plus size and timing tables |
| [VIDEO-386.csv](../VIDEO-386.csv) | Seven 1080p videos at 386 frames or more. The 21 rows reproduce the three-codec subset of summary.csv, with hashes and trial counts. |
| [8K trials](../8K-RUNS.csv) and [8K-summary.csv](8K-summary.csv) | Separate 8K records and three-trial summaries, excluded from every main calculation |
| [packets.csv](packets.csv) | Six complete UVG archive decompositions, with frame-command counts |
| [groups.csv](groups.csv) | UVG zero-based group number, offset of length word, first frame, population, full extent including length and metadata mode |
| [frames.csv](frames.csv) | UVG packet bytes by zero-based frame. Frame overhead excludes file and group prefixes. Add 38 file bytes and ten bytes per group to the frame sums. |
| [formats.csv](formats.csv) | Format 50 layout names and signatures |
| [vheng-yuv.json](vheng-yuv.json) | Six raw-layout entries for the UVG input folder |
| [environment.txt](environment.txt) | Tool hashes, operating system and FFmpeg configuration |

Timing rows use `<386` for fewer than 386 frames and `386+` for 386 or more. The separate 8K files carry their own label. Each codec has three observations per matched input. For each operation, medians are recorded to six decimal places before aggregation. Time multiples divide RC6 seconds by reference seconds. Saved percentages divide summed bytes saved by summed reference bytes. One complete archive per title and layout enters those sums. The column `vheng_smaller` counts strict size wins. The category Main includes 55 files against FFV1, 48 videos against x264 and seven grayscale inputs against JPEG XL.

Reference times are from earlier sessions on the same host. The UVG packet counts describe archives whose lengths and SHA-256 digests match every recorded repetition. The settings and scope appear in the [benchmark protocol](../BENCHMARKS.md) and the [8K supplement](../8K.md).

Main 8-bit 4:2:2 conversions used FFmpeg `scale=iw:ih:flags=area+accurate_rnd:out_h_chr_pos=128,format=yuv422p` on the corresponding 4:4:4 sources. The two 8-bit pilots used bilinear scaling with accurate rounding and bitexact flags. The 10-bit 4:2:2 copies used that bilinear rule on the first 96 frames of the corresponding 4:2:0 sources. Each conversion precedes timing. Losslessness starts at the converted file.

CThead and MRbrain are the smaller Stanford inputs. MR-Brain is the separate 448-slice volume. No external rank conversion is included. JPEG XL archive hashes can differ due to ZIP timestamps. The records preserve each actual hash. The benchmark does not claim coverage of all 251 input formats.

Run `python verify.py` from this directory to check file manifests, trial counts, recorded hashes, median timings and archive composition against the tables. This check does not reread video files. See the [benchmark protocol](../BENCHMARKS.md).

**UVG source.** A. Mercat, M. Viitanen and J. Vanne, [UVG dataset: 50/120fps 4K sequences for video codec analysis and development](https://doi.org/10.1145/3339825.3394937), ACM MMSys, 2020. These runs use the [Ultra Video Group 1080p downloads](https://ultravideo.fi/dataset.html). The provider lists [CC BY-NC 3.0](https://creativecommons.org/licenses/by-nc/3.0/). The listed ReadySetGo sequence has the local filename stem ReadySteadyGo. This package includes measurements and source hashes. Obtain the footage from the provider.
