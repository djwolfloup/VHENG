# VHENG · Operating guide

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

## Contents

- [1. Verify the Windows build](#1-verify-the-windows-build)
- [2. Compress and restore a video](#2-compress-and-restore-a-video)
- [3. Supply a raw layout](#3-supply-a-raw-layout)
- [4. How the archive is built](#4-how-the-archive-is-built)
- [5. Reading the benchmark results](#5-reading-the-benchmark-results)
- [Per-input charts](#per-input-charts)
- [Where the bytes go](#where-the-bytes-go)
- [Further reading](#further-reading)

VHENG compresses decoded video samples and grayscale sequences losslessly. It accepts video files through FFmpeg or raw frames with a declared layout. Decoding restores tightly packed image samples. Keep the original for audio, subtitles, container metadata and the original compressed stream.

**Archive compatibility.** Format 50 alone does not establish compatibility. RC7 checks the stream signature and named pixel format. Keep the matching decoder for older archives and verify restored samples before migrating. Use a fresh destination for each command.

## 1. Verify the Windows build

Extract the Windows x64 package to a writable directory. Keep `VHENG.exe` and its four DLLs together. In PowerShell, compare the executable hash with the release record before running it.

~~~powershell
Get-FileHash .\VHENG.exe -Algorithm SHA256
.\VHENG.exe --version
.\VHENG.exe --formats
~~~

Download the [49-frame grayscale sample](checks/depth-demo-32x24-gray16le.yuv) from the documentation or copy it from the offline guide’s `checks` folder into the executable directory. Use a directory without existing output files.

~~~powershell
$raw = '.\depth-demo-32x24-gray16le.yuv'
.\VHENG.exe --compress $raw demo.vheng 32x24 gray16le 30
.\VHENG.exe --info demo.vheng
.\VHENG.exe --decompress demo.vheng restored.yuv
Get-FileHash -LiteralPath $raw, .\restored.yuv -Algorithm SHA256
~~~

The input and restored files should each contain 75,264 bytes and share this SHA-256 digest.

`5b528e42e53eb8c90178c0df68639ed28511be0722821af35b6c598a66e0566e`

The RC7 sample archive is 1,116 bytes and reports QD016. At 24 rows this fixture uses one region and exercises a final group of one frame. A different archive hash can indicate a different encoder. Only the restored hash answers whether the active samples were recovered.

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

The displayed compression ratio compares active image bytes with archive bytes. Lossless storage of a decoded MP4 can exceed the size of the original compressed file.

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

![Encoding and decoding pipeline](figures/pipeline.svg)

Each group starts with a spatially coded frame and holds at most 48 frames. Its prediction references and probability counts remain local to the group. A video frame can use spatial prediction, the preceding frame at the same position or a displaced version of that frame. The encoder selects the mode and writes the decisions the reader needs.

When both primary dimensions are at least 32 samples, the primary plane has four independent regions. Each starts with its own spatial boundary and carries its own probability counts to the next frame. The regions can all read the same completed reference. Secondary planes are separate tasks.

![Regional task ownership for a two-worker group](figures/regions.svg)

For 16-bit grayscale, a group can instead use a sorted table of up to 4,096 actual values. The decoder reconstructs the rank of each sample, then replaces each rank with its original value. Constant groups store one level. No intensity rounding or display transform is involved.

**Prediction example.** With left 100, above 104 and upper-left 102, the spatial estimate is 102. An actual sample of 102 needs only the zero decision. For 103 the encoder records a miss and encodes a magnitude of one and its direction when needed. The decoder adds the signed error to recover 103 exactly.

## 5. Reading the benchmark results

Use the median elapsed time and median complete archive bytes for each input and codec. Sum these medians over matching inputs before computing ratios. MB and GB are decimal. Timing includes application launch, file I/O and writing raw output. Preparation and SHA-256 verification are outside the timing interval. Shorter times are better.

RC7 and FFV1 Fast-32 each have three new runs. Lossless x264 and JPEG XL each have five stored runs from earlier sessions. The main comparison excludes both 8K recordings. Different layouts of a title count as separate inputs.

### Archive size and elapsed time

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

## Per-input charts

Each chart compares only like-for-like sources. Bars share a scale within each input and metric. The numbers remain comparable across rows. Shorter bars indicate fewer bytes or less time. The [benchmark tables](BENCHMARKS.md) provide the numeric differences.


### Longer 1080p video



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|3,844.419|67.290|39.436|
|FFV1 Fast-32|3,930.325|23.021|24.370|
|Lossless x264|4,167.297|102.658|26.818|


![Longer 1080p video archive size and elapsed times for 7 inputs](figures/long0.svg)



### 8-bit 4:2:0



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|582.332|29.033|10.350|
|FFV1 Fast-32|623.149|4.736|5.580|
|Lossless x264|691.023|19.655|8.211|


![8-bit 4:2:0 archive size and elapsed times for 7 inputs](figures/short4200.svg)


![8-bit 4:2:0 archive size and elapsed times for 3 inputs](figures/short4207.svg)



### 8-bit 4:2:2



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|749.721|34.762|14.022|
|FFV1 Fast-32|811.557|6.694|7.781|
|Lossless x264|933.138|25.605|10.538|


![8-bit 4:2:2 archive size and elapsed times for 7 inputs](figures/short4220.svg)


![8-bit 4:2:2 archive size and elapsed times for 5 inputs](figures/short4227.svg)



### 8-bit 4:4:4



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|634.333|29.563|15.394|
|FFV1 Fast-32|701.457|6.935|7.744|
|Lossless x264|890.053|25.495|9.976|


![8-bit 4:4:4 archive size and elapsed times for 7 inputs](figures/short4440.svg)


![8-bit 4:4:4 archive size and elapsed times for 3 inputs](figures/short4447.svg)



### 10-bit 4:2:0 and 4:2:2



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|495.259|17.314|6.798|
|FFV1 Fast-32|544.703|3.102|3.641|
|Lossless x264|529.644|10.483|6.133|


![10-bit 4:2:0 and 4:2:2 archive size and elapsed times for 7 inputs](figures/ten0.svg)


![10-bit 4:2:0 and 4:2:2 archive size and elapsed times for 2 inputs](figures/ten7.svg)



### 16-bit grayscale



|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|302.454|5.760|3.824|
|FFV1 Fast-32|351.323|2.007|2.198|
|JPEG XL 9|310.550|599.480|31.510|


![16-bit grayscale archive size and elapsed times for 7 inputs](figures/gray0.svg)


## Where the bytes go

The six UVG sequences contain 3,600 frames. Their RC7 archives total **3,646,872,423 bytes**. First-plane zero decisions and nonzero errors account for **70.12%**. This measures stored bytes, not the share of decoding time.

![Complete UVG packet sizes](figures/packets.svg)

The packet audit reads six re-created archives with the same SHA-256 digests as the timed runs. The [frame ledger](evidence/packets.csv) assigns file and group prefixes to their first frame. Maps include their tag. Length fields, timestamps, commands and other framing count as overhead.


|Input|Y zero MB|Y error MB|Color MB|Motion + maps MB|Other MB|Total MB|
|---|---:|---:|---:|---:|---:|---:|
|Beauty|90.815|444.149|247.773|0.093|0.022|782.853|
|Bosphorus|137.276|220.349|141.082|1.077|0.027|499.811|
|HoneyBee|110.589|350.622|198.900|0.507|0.026|660.645|
|Jockey|119.553|305.577|180.219|0.128|0.023|605.500|
|ReadySteadyGo|127.517|264.238|163.797|0.900|0.026|556.477|
|YachtRide|127.651|258.846|153.961|1.103|0.026|541.586|
|Total|713.401|1,843.780|1,085.733|3.808|0.150|3,646.872|



## Further reading

- [Operating guide](BEGINNERS-GUIDE.md) · [PDF](BEGINNERS-GUIDE.pdf)
- [Technical manual](TECHNICAL-MANUAL.md) · [PDF](TECHNICAL-MANUAL.pdf)
- [Format and packet specification](FORMAT_CURRENT.md) · [Supported layouts](FORMAT50-UPDATE.md)
- [Benchmarks](BENCHMARKS.md) · [PDF](BENCHMARKS.pdf) · [Median results](evidence/summary.csv)
- [Seven longer 1080p videos](VIDEO-386.html) · [PDF](VIDEO-386.pdf) · [CSV](VIDEO-386.csv)
- [8K supplement](8K.md) · [PDF](8K.pdf) · [Trials](8K-RUNS.csv)
- [Release notes](RELEASE-NOTES.md) · [Project](PROJECT.md) · [Build record](BUILD_RESULT.txt)
- [Evidence guide](evidence/README.md) · [Raw input manifest](evidence/inputs.csv) · [Third-party notices](THIRD_PARTY.txt)
