# VHENG · Benchmark report

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

## Contents

- [Archive size and elapsed time](#archive-size-and-elapsed-time)
- [Individual results](#individual-results)
- [Processor time](#processor-time)
- [Packet breakdown](#packet-breakdown)
- [Test protocol](#test-protocol)
- [Reproduction](#reproduction)

Use the median elapsed time and median complete archive bytes for each input and codec. Sum these medians over matching inputs before computing ratios. MB and GB are decimal. Timing includes application launch, file I/O and writing raw output. Preparation and SHA-256 verification are outside the timing interval. Shorter times are better.

RC7 and FFV1 Fast-32 each have three new runs. Lossless x264 and JPEG XL each have five stored runs from earlier sessions. The main comparison excludes both 8K recordings. Different layouts of a title count as separate inputs.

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

## Individual results



### Longer 1080p video



|Input|Frames|RC7 MB|vs Fast-32¹|vs Lossless x264¹|RC7 s|Fast-32 s|Lossless x264 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Test Video 1|398|197.547|+6.86%|+6.26%|2.942|1.785|1.508|
|Beauty|600|782.853|+1.35%|+6.57%|6.848|4.483|4.841|
|Bosphorus|600|499.811|+2.48%|+8.37%|5.624|3.298|3.187|
|HoneyBee|600|660.645|+2.29%|+6.18%|6.317|4.016|4.213|
|Jockey|600|605.500|+1.00%|+8.53%|5.975|3.705|3.616|
|ReadySteadyGo|600|556.477|+3.34%|+5.68%|5.970|3.633|3.357|
|YachtRide|600|541.586|+1.29%|+12.23%|5.760|3.451|6.096|

¹ Positive percentages mean fewer bytes with RC7. The last three columns show median decode seconds.



### 8-bit 4:2:0



|Input|Frames|RC7 MB|vs Fast-32¹|vs Lossless x264¹|RC7 s|Fast-32 s|Lossless x264 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Badminton420|96|56.583|+2.87%|+16.15%|1.008|0.540|0.795|
|BasketballDrill420|96|63.945|+4.92%|+14.75%|1.079|0.576|0.866|
|BasketballPass420|96|65.441|+2.68%|+13.81%|1.082|0.578|0.862|
|BicycleDriving420|96|44.212|+2.52%|+26.24%|0.917|0.457|0.709|
|Dancing420|96|61.756|+10.71%|+15.27%|1.059|0.594|0.830|
|FourPeople420|96|59.654|+10.27%|+14.51%|1.045|0.578|0.780|
|ParkWalking420|96|50.551|+8.22%|+19.21%|0.977|0.537|0.821|
|Running420|96|66.719|+5.22%|+10.84%|1.107|0.595|0.854|
|ShakingHands420|96|65.541|+11.52%|+12.46%|1.132|0.621|0.932|
|Snooker420|96|47.929|+3.86%|+16.96%|0.945|0.504|0.762|

¹ Positive percentages mean fewer bytes with RC7. The last three columns show median decode seconds.



### 8-bit 4:2:2



|Input|Frames|RC7 MB|vs Fast-32¹|vs Lossless x264¹|RC7 s|Fast-32 s|Lossless x264 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Badminton422|96|58.534|+4.35%|+20.78%|1.110|0.616|0.819|
|BasketballDrill422|96|67.755|+6.03%|+22.27%|1.194|0.669|0.914|
|BasketballPass422|96|68.144|+4.21%|+19.74%|1.187|0.660|0.896|
|BicycleDriving422|96|47.202|+4.59%|+29.33%|1.062|0.538|0.772|
|Dancing422|96|68.267|+10.74%|+17.83%|1.219|0.699|0.871|
|FourPeople422|96|62.766|+10.22%|+17.92%|1.183|0.659|0.856|
|ParkWalking422|96|54.298|+9.12%|+23.18%|1.115|0.622|0.854|
|Running422|96|70.538|+5.94%|+14.54%|1.239|0.685|0.905|
|ShakingHands422|96|67.701|+12.05%|+16.28%|1.233|0.701|0.976|
|Snooker422|96|49.190|+5.44%|+19.68%|1.090|0.575|0.784|
|BasketballPass422pilot|96|67.781|+4.16%|+20.01%|1.175|0.660|0.913|
|ShakingHands422pilot|96|67.545|+12.05%|+16.39%|1.214|0.698|0.978|

¹ Positive percentages mean fewer bytes with RC7. The last three columns show median decode seconds.



### 8-bit 4:4:4



|Input|Frames|RC7 MB|vs Fast-32¹|vs Lossless x264¹|RC7 s|Fast-32 s|Lossless x264 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Badminton444|96|59.322|+6.88%|+28.58%|1.496|0.743|0.960|
|BasketballDrill444|96|70.519|+8.14%|+30.84%|1.578|0.801|1.107|
|BasketballPass444|96|69.964|+6.60%|+29.10%|1.559|0.805|1.021|
|BicycleDriving444|96|47.793|+7.26%|+37.50%|1.410|0.660|0.891|
|Dancing444|96|73.786|+12.19%|+26.59%|1.692|0.849|1.020|
|FourPeople444|96|64.587|+12.05%|+26.55%|1.574|0.790|0.980|
|ParkWalking444|96|56.825|+11.08%|+32.47%|1.551|0.752|1.028|
|Running444|96|73.248|+7.96%|+24.25%|1.583|0.821|0.992|
|ShakingHands444|96|68.669|+13.49%|+26.49%|1.538|0.827|1.073|
|Snooker444|96|49.618|+8.48%|+26.13%|1.413|0.697|0.904|

¹ Positive percentages mean fewer bytes with RC7. The last three columns show median decode seconds.



### 10-bit 4:2:0 and 4:2:2



|Input|Frames|RC7 MB|vs Fast-32¹|vs Lossless x264¹|RC7 s|Fast-32 s|Lossless x264 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Bear|82|31.330|+19.82%|+18.38%|0.567|0.293|0.503|
|DBLK|8|0.181|+23.35%|-1.20%|0.027|0.046|0.065|
|DrivingPOV|130|111.535|+8.51%|+0.12%|1.281|0.718|1.152|
|MeridianShore|49|78.182|+4.27%|+7.51%|1.395|0.582|1.034|
|RollerCoaster|130|95.769|+5.14%|+1.48%|1.126|0.621|1.028|
|WP|256|4.846|+47.36%|+19.34%|0.165|0.111|0.140|
|WPP|48|1.665|+47.24%|+15.91%|0.067|0.068|0.111|
|DrivingPOV422|96|91.986|+10.10%|+9.84%|1.114|0.646|1.120|
|RollerCoaster422|96|79.765|+7.43%|+9.01%|1.055|0.556|0.982|

¹ Positive percentages mean fewer bytes with RC7. The last three columns show median decode seconds.



### 16-bit grayscale



|Input|Frames|RC7 MB|vs Fast-32¹|vs JPEG XL 9¹|RC7 s|Fast-32 s|JPEG XL 9 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|CT-Colon|432|86.665|+5.19%|-1.93%|0.977|0.495|5.891|
|CT-Lung|493|84.047|+14.48%|+7.75%|0.851|0.541|6.187|
|CThead|113|4.212|+12.89%|+1.67%|0.091|0.075|1.029|
|Freiburg|595|18.456|+53.62%|+2.61%|0.516|0.327|6.547|
|MR Brain (448)|448|85.405|+3.67%|-1.10%|1.003|0.486|5.989|
|MR-Breast|390|17.821|+18.28%|+13.73%|0.291|0.192|4.876|
|MR Brain (109)|109|5.848|+10.74%|+3.31%|0.095|0.083|0.991|

¹ Positive percentages mean fewer bytes with RC7. The last three columns show median decode seconds.

## Processor time

The table sums per-input medians of process CPU time. The last two columns divide CPU seconds by elapsed decode seconds for each codec. These are utilization estimates, not a count of allocated threads.


|Subset|RC7 CPU s|Fast-32 CPU s|RC7 ratio|Fast-32 ratio|
|---|---:|---:|---:|---:|
|Short video|349.58|291.31|7.51|11.77|
|Long video|471.41|360.39|11.95|14.79|
|Grayscale|36.95|27.55|9.66|12.53|

The shorter inputs show the largest utilization difference. RC7 also used more CPU seconds on all three subsets. Elapsed time alone cannot identify how much work can be removed.

## Packet breakdown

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


## Test protocol

**Host.** Windows 11, Intel Core i9-11900K, eight physical cores and sixteen logical processors. The harness ran one codec process at a time. For the 55 regular inputs it rotated the start by 0, 17 and 37 positions, alternating codec order. It processed each 8K recording separately after extracting its raw frames. The new tests used drive C for restored output. No rejected timing outliers were removed.

**FFV1 Fast-32** is this project's label for an FFmpeg 9.1 configuration. The pilot compared 16, 24 and 32 slices with `range_tab` and context 1, plus 16-slice context 0 and Rice alternatives. It selected by decode time among results within 1% of the smallest pilot archive on each of three clips. The selected single-pass profile uses FFV1 level 3, 32 slices, context 1, range_tab, GOP 48, no slice CRC and bitexact Matroska. Encoding uses automatic threading. Decoding uses automatic threading except for 16 threads on 8K. The pilot did not establish a universal fastest setting.

**Stored references.** The H.264 comparison uses lossless libx264, medium preset, QP 0, GOP 48 and scene-cut detection off. The grayscale comparison uses libjxl at distance 0 and effort 9. Each slice is a separate image in an uncompressed ZIP. Timings include the wrapper operations. These records were reused without rerunning either codec. Timing comparisons across sessions are less controlled than the paired FFV1 runs.

**Reading the totals.** Savings = 100 × (1 − sum of RC7 bytes / sum of reference bytes). Extra decode time = 100 × (sum of RC7 seconds / sum of reference seconds − 1). Throughput divides total frames by summed median seconds. All elapsed comparisons include output. A CPU-second is one second charged to one logical processor. The ratio of CPU seconds to elapsed seconds estimates concurrent utilization across the process, including the runtime. It cannot isolate cache, storage or scheduler effects.
## Reproduction

Download the matching raw input and check dimensions, frame rate, layout and raw SHA-256 against the [input manifest](evidence/inputs.csv). Use separate empty output paths and the same storage volume. The following PowerShell commands illustrate the Beauty comparison. Use the supplied build with its DLLs and the external FFmpeg executable described in the [environment record](evidence/environment.txt).

~~~powershell
$src = 'Beauty_1920x1080_120fps_420_8bit_YUV.yuv'
.\VHENG.exe --compress $src beauty.vheng 1920x1080 yuv420p 120
.\VHENG.exe --decompress beauty.vheng beauty-vheng.yuv
ffmpeg -nostdin -v error -n -xerror -f rawvideo -pixel_format yuv420p `
  -video_size 1920x1080 -framerate 120 -i $src -map 0:v:0 -map_metadata -1 `
  -c:v ffv1 -level 3 -coder range_tab -context 1 -g 48 -slices 32 `
  -slicecrc 0 -pix_fmt +yuv420p -fps_mode passthrough -fflags +bitexact `
  -flags:v +bitexact beauty.mkv
ffmpeg -nostdin -v error -n -xerror -threads 0 -i beauty.mkv -map 0:v:0 `
  -fps_mode passthrough -c:v rawvideo -pix_fmt +yuv420p -f rawvideo beauty-ffv1.yuv
Get-FileHash $src,beauty-vheng.yuv,beauty-ffv1.yuv -Algorithm SHA256
~~~

Check the exit status after each invocation. Repeat with fresh destinations. Keep hashes outside timed sections. For 8K use `-threads 16` on the decode command. Source decoding, range conversion, autorotation or a different pixel format can change the benchmark input. Compare raw hashes before investigating codec differences.

[All main trials](evidence/runs.csv) · [Verification instructions](evidence/README.md) · [8K supplement](8K.md)
