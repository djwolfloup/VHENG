# VHENG · Engineering overview

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

## Inputs and restoration

VHENG compresses decoded video samples and grayscale sequences losslessly. It accepts video files through FFmpeg or raw frames with a declared layout. Decoding restores tightly packed image samples. Keep the original for audio, subtitles, container metadata and the original compressed stream.

The Windows x64 build recognizes 251 FFmpeg pixel layouts. These include 8-bit and 10-bit YUV in 4:2:0, 4:2:2 and 4:4:4, packed RGB and RGBA, and 16-bit grayscale. Decoder availability, geometry and actual storage determine whether a file can be read. For raw video, supply dimensions, layout and frame rate.


## Data flow

![Encoding and decoding pipeline](figures/pipeline.svg)

Each group starts with a spatially coded frame and holds at most 48 frames. Its prediction references and probability counts remain local to the group. A video frame can use spatial prediction, the preceding frame at the same position or a displaced version of that frame. The encoder selects the mode and writes the decisions the reader needs.

When both primary dimensions are at least 32 samples, the primary plane has four independent regions. Each starts with its own spatial boundary and carries its own probability counts to the next frame. The regions can all read the same completed reference. Secondary planes are separate tasks.

![Regional task ownership for a two-worker group](figures/regions.svg)

For 16-bit grayscale, a group can instead use a sorted table of up to 4,096 actual values. The decoder reconstructs the rank of each sample, then replaces each rank with its original value. Constant groups store one level. No intensity rounding or display transform is involved.

## Development and evidence

The project used AI-assisted implementation and analysis. Human decisions set the reconstruction target, acceptable processing cost, test inputs and adoption criteria. A change to prediction affects the error sequence. A change to entropy coding can reduce the cost of the same errors. The development process examined those mechanisms separately and used whole archives to measure their combined effect.

All 171 RC7 runs and 171 Fast-32 runs matched the SHA-256 of their respective raw inputs. Both codecs produced one repeatable archive digest per input. The 285 reference runs also have matching restored hashes. These checks cover the 57 benchmark inputs. The format inventory is larger than the tested set.

## Archive size and elapsed time

On **55 non-8K inputs**, RC7 produced a smaller file than FFV1 Fast-32 every time. It used **5.08% fewer bytes** overall. Across 48 videos it used **12.55% fewer bytes** than lossless x264. Across seven grayscale sequences it used **2.61% fewer bytes** than JPEG XL at effort 9. The [two 8K recordings](8K.md) are reported separately.



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|6,608.518|183.722|89.823|
|FFV1 Fast-32|6,962.513|46.495|51.315|

The RC7 total is 354.0 MB smaller. Fast-32 decoded the collection in 51.32 seconds against 89.82 seconds for RC7. RC7 took 75.04% longer and won two individual decode comparisons, DBLK and WPP.

### Video · 48 inputs


|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|6,306.064|177.962|85.999|
|FFV1 Fast-32|6,611.190|44.489|49.117|
|Lossless x264|7,211.155|183.896|61.676|

RC7 produced smaller files than lossless x264 on 47 of 48 videos. On DBLK it used 2,153 additional bytes.

### Grayscale · seven sequences


|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|302.454|5.760|3.824|
|FFV1 Fast-32|351.323|2.007|2.198|
|JPEG XL 9|310.550|599.480|31.510|

RC7 used 13.91% fewer bytes than Fast-32. It produced smaller files than JPEG XL on five of seven sequences. JPEG XL won on CT Colon and the 448-frame MR Brain sequence. JPEG XL required 104.1 times the total RC7 encode time and 8.24 times its decode time in the saved runs.

### Video timing by length



|Video subset|Inputs|RC7 encode s|Fast-32 s|x264 s|RC7 decode s|Fast-32 s|x264 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Under 386 frames|41|110.672|21.468|81.237|46.562|24.747|34.858|
|386+ frames|7|67.290|23.021|102.658|39.436|24.370|26.818|

The seven longer inputs contain 3,998 frames. RC7 decoded 101.4 frames/s across this subset, Fast-32 164.1 and x264 149.1. These averages do not guarantee playback at the source frame rate. The 41 shorter videos include multiple resolutions and formats.

### Grayscale timing by length



|Grayscale subset|Inputs|RC7 encode s|Fast-32 s|JXL s|RC7 decode s|Fast-32 s|JXL s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Under 386 slices|2|0.383|0.138|27.978|0.186|0.158|2.019|
|386+ slices|5|5.377|1.869|571.502|3.638|2.040|29.491|

The larger subset includes Freiburg Desk and four medical volumes. The smaller subset contains CT Head and the 109-slice MR Brain sequence.


- [Operating guide](BEGINNERS-GUIDE.md) · [PDF](BEGINNERS-GUIDE.pdf)
- [Technical manual](TECHNICAL-MANUAL.md) · [PDF](TECHNICAL-MANUAL.pdf)
- [Format and packet specification](FORMAT_CURRENT.md) · [Supported layouts](FORMAT50-UPDATE.md)
- [Benchmarks](BENCHMARKS.md) · [PDF](BENCHMARKS.pdf) · [Median results](evidence/summary.csv)
- [Seven longer 1080p videos](VIDEO-386.html) · [PDF](VIDEO-386.pdf) · [CSV](VIDEO-386.csv)
- [8K supplement](8K.md) · [PDF](8K.pdf) · [Trials](8K-RUNS.csv)
- [Release notes](RELEASE-NOTES.md) · [Project](PROJECT.md) · [Build record](BUILD_RESULT.txt)
- [Evidence guide](evidence/README.md) · [Raw input manifest](evidence/inputs.csv) · [Third-party notices](THIRD_PARTY.txt)
