# VHENG technical manual

Format 50 RC4 · Windows x64

VHENG stores the active samples of a video stream or grayscale sequence. This manual specifies the three RC4 representations, the order in which state is updated, the archive fields and the tests used to verify reconstruction. Sections 1–4 cover input and execution. Sections 5–10 describe the codec. Sections 11–13 document the implementation, comparisons and evidence.

All frame, plane, group and sample indices are zero-based. Lengths are in bytes unless a unit is specified. A group spans 48 frames except for the final partial group. The binary version is 50.

### Contents

1. [Release identity and reconstruction contract](#s1)
2. [Building and operating VHENG](#s2)
3. [Ingest and upfront dispatch](#s3)
4. [Pipeline and ownership](#s4)
5. [Video motion search and tile selection](#s5)
6. [Native-word prediction and storage](#s6)
7. [Reversible grayscale palettes](#s7)
8. [Raster prediction, zero decisions and nonzero errors](#s8)
9. [Archive grammar and group indexing](#s9)
10. [Parallel reconstruction, throughput and memory](#s10)
11. [Development and release verification](#s11)
12. [Benchmark protocol and interpretation](#s12)
13. [Verified results and comparison graphs](#s13)


![Group construction and reconstruction in source order](figures/pipeline.svg)



### Release files

For command examples and per-file graphs, see the [operating guide](BEGINNERS-GUIDE.md). [Benchmark tables](BENCHMARKS.md) include individual measurements. [Stream reference](FORMAT_CURRENT.md) contains sections 1–10 as a separate document.

<a id="s1"></a>

## 1. Release identity and reconstruction contract

| Stream signature | Sample domain | Group options |
|---|---|---|
| **QB016** | Byte planes, including ordinary planar 8-bit YUV | Eligible layouts compare spatial, same-position and searched previous-frame predictions for luma. Other planes can use same-position prediction. Remaining layouts code bytes spatially. |
| **QQ016** | Native little-endian 10-bit planar 4:2:0 | Same reference search, tile selection, value models and ordered coding as 8-bit video. A group storage mode preserves all 16 stored bits. |
| **QD016** | Native little-endian 16-bit grayscale | Native words use spatial prediction or local quarter-pixel refinement on selected tiles. Palette groups code sorted ranks spatially. |

**Meaning of lossless.** For a raw YUV source, the appropriate comparison is the original native file versus the raw reconstruction. For an MP4 or MKV, compare against the selected FFmpeg-decoded native planes using the same orientation, pixel format and frame order. HEVC input can already contain lossy reconstruction artifacts. VHENG preserves those reconstructed samples as faithfully as any other samples. It does not regenerate the original camera signal or original HEVC packets.

The archive carries video timestamps and selected presentation fields. Decoding to a raw file emits picture data. Audio, subtitles, original container structure, arbitrary metadata and a display-rotation matrix are outside the reconstruction contract. A raw-file hash tests plane bytes. It cannot test timestamp or color-metadata preservation.

Check the five-byte signature and binary version byte 50 together. RC4 accepts only the three signatures above. Use the matching earlier application for older recordings. The selected signature determines the value path and the interpretation of the motion packets.

<a id="s2"></a>

## 2. Building and operating VHENG

Extract the Windows x64 runtime into one directory. Keep avcodec-62.dll, avformat-62.dll, avutil-60.dll and swresample-6.dll beside VHENG.exe. Run the executable without arguments for the interactive menu. The source package uses the MSYS2 UCRT64 C++ toolchain, zlib development files, nlohmann/json headers and the supplied FFmpeg SDK. The reference compiler is GCC 15.2.0.

~~~powershell
# In the extracted source directory
.\Build.ps1 -CompileChecks                 # Build and test the review executable
.\Build.ps1 -CompileChecks -Install        # Also replace the project-root executable
.\VHENG.exe                               # Open the interactive menu
~~~

A plain build goes to build\review. When reporting a test, record which executable you ran. A locally rebuilt executable can have a different binary hash. The archive hash and the decoded-native hash test different properties.

~~~powershell
.\VHENG.exe --compress 'D:\Clips\input.mp4' 'D:\Archives\input.vheng'
.\VHENG.exe --compress 'D:\Clips\sample.yuv' 'D:\Archives\sample.vheng' 1920x1080 yuv420p 30000/1001
.\VHENG.exe --decompress 'D:\Archives\sample.vheng' 'D:\Restored\sample.yuv'
Get-FileHash 'D:\Clips\sample.yuv','D:\Restored\sample.yuv' -Algorithm SHA256
~~~

**Raw settings.** A headerless byte sequence has no unique interpretation as width, height, sampling layout and time base. Supply the three arguments or put a vheng-yuv.json filename map in the input file’s folder. Matching is case-insensitive. The interactive batch can fall back to its saved raw settings. Using the wrong but size-compatible layout can pass the frame-size divisibility check.

~~~json
{
  "420 USTC_BicycleDriving.yuv": "1920x1080 yuv420p 30",
  "444 USTC_BasketballPass.yuv": "1920x1080 yuv444p 30"
}
~~~

Here is a complete round trip for a 640 × 480 grayscale sequence.

~~~powershell
.\VHENG.exe --compress 'depth.yuv' 'depth.vheng' 640x480 gray16le 30
.\VHENG.exe --decompress 'depth.vheng' 'restored.yuv'
Get-FileHash 'depth.yuv','restored.yuv' -Algorithm SHA256
~~~

Use the acquisition dimensions and rate of your sequence. For native ten-bit input, specify yuv420p10le. Check the headerless layout carefully. A wrong layout may still divide the file into an integral number of frames and pass a byte comparison. When building from an extracted source ZIP, run Build.ps1 from that directory. The bundled PowerShell checks pin the two-group demonstration to its complete A02 archive hash. From the source root, run `python checks/range-check.py` to compare the range writer and reader with an independent arbitrary-precision integer implementation. This optional check uses Python 3 and the UCRT64 compiler.

<a id="s3"></a>

## 3. Ingest and upfront dispatch

For container input, FFmpeg opens the demuxer, reads stream information and selects the best video stream. The source feeds packets for that stream to the decoder, drains available frames and flushes at end of input. Decoder thread count is hardware concurrency divided by four, clamped to 1–16. This is separate from the codec’s motion helper pool.

For raw input, VHENG configures FFmpeg’s rawvideo demuxer with the declared layout and rate and checks that the input contains an integral positive number of frames. At the first decoded frame it establishes a stable layout. A corrupt frame, a resolution change or a pixel-format change within the file causes failure.

Layout uses FFmpeg’s active row sizes and plane heights. For each plane, VHENG allocates contiguous storage and copies the active row bytes using the **signed source stride**. FFmpeg alignment padding is excluded. Once the active bytes and frame metadata are owned by VHENG, it releases the decoder frame. The layout checks dimensions in 1–65,535, one to four addressable planes, and at most 512 MiB per native plane. Hardware surfaces, paletted formats and bitstream-packed descriptor types are excluded by the layout checks.

The encoder establishes the group routine from the layout before processing its frames. The decoder establishes the matching routine from the signature and layout before it schedules groups. For an even-sized eight-bit 4:2:0 picture each chroma plane holds one quarter as many samples as luma. For odd sizes, native 4:2:0 chroma dimensions use ceiling division. In 4:4:4, all three planes have full dimensions.

In gray16le, a 640×480 frame contains 307,200 prediction positions in 614,400 bytes. In yuv420p10le, each plane is also stored at two bytes per sample, but prediction is bounded to 1,023. Native gradients and signed errors use wider arithmetic. In the byte path, motion eligibility requires an 8-bit first component, first-plane row width equal to picture width, and a non-RGB descriptor. Other supported byte layouts use spatial coding of active row bytes.

<a id="s4"></a>

## 4. Pipeline and ownership

| Stage | Work | Owner or result |
|---|---|---|
| Extract | Decode the input stream, copy active rows and capture timestamps and metadata. | Frame owns its native plane buffers. |
| Admit | Collect up to 48 frames in file order. | Each runnable group owns its references, adaptive models and output packets. |
| Classify | Check grayscale palette eligibility or classify ten-bit storage where applicable. | The group determines how subsequent frame prefixes and packet roles are interpreted. |
| Predict | Select a reference and tile map where the layout supports motion. Palette-coded samples always use rank-space spatial prediction. | Selected instructions and any required warped reference. |
| Emit values | Walk native planes in causal raster order. Emit zero decisions and nonzero error symbols. | Separate arithmetic packets for each plane and frame. |
| Publish | Measure completed packet lengths, write the group envelope, then write the packet spans in prescribed order. | Group extent can be indexed by the reader without decoding its pixels. |

References, probability counts and raster history have different lifetimes. References and probabilities carry within one group. Row histories restart for each plane image. Arithmetic intervals restart at each packet. Frames 0–47 therefore share learning, while frame 48 can start independently. Worker completion order has no effect on the order of published groups.

### State lifetimes

| State | Reset or release boundary |
|---|---|
| Process layout and codec dispatch | Fixed after the input layout or archive header is validated. |
| Previous native planes | Replaced after the current frame finishes. No reference crosses a group boundary. |
| Probability counts | Updated in symbol order within a group. A new group starts from defined priors. |
| Error neighbours and raster scratch | Logical history resets at each plane image. Dimensioned storage can be reused. |
| Probability interval | Independent per packet. Termination belongs to that packet. |
| Group output | Retained until earlier groups have been published. |

<a id="s5"></a>

## 5. Video motion search and tile selection

| Mode | Reference used to sample pixels | Encoder search |
|---|---|---|
| 0 | Spatial luma throughout | None |
| 5 | Preceding frame at the same position | None |
| 6 | Preceding frame with a quarter-pixel displacement per selected tile | Interpolated grid seed, then full tile scoring |

The first frame of every group is spatial in every plane. Each subsequent frame can reference only the immediately preceding reconstruction in the same group. The encoder keeps one previous plane per component. Mode 5 borrows that plane directly. Mode 6 owns the interpolated samples. A new frame replaces the retained plane after its consumers finish. Group state is discarded at the boundary.

For eligible video layouts the writer starts with spatial luma, scores the same-position alternative and then scores the directly searched alternative. Equal scores keep the earlier candidate. Secondary planes make independent choices. A frame with fully spatial luma can still use its preceding color planes.

**Searching a node.** Nodes lie on a 32-pixel grid. For each, the encoder tries integer displacement components from −8 to +8 in nested y/x order. Interior nodes sample 8×8 positions, four pixels apart, around the node. Boundary nodes clip the sampling window, and reference coordinates saturate to the image edge. The score is 32 times sampled absolute difference plus the Manhattan length of the displacement. Strict improvement replaces the winner. An incomplete row sum that already makes winning impossible ends evaluation of that candidate. These node scores locate vectors. They differ from the tile scores used to choose a frame reference.

A winning node at the search boundary may extend one ring at a time. Each step checks the next reachable edge in the direction of the winning component, then its corner when both axes qualify, then offsets −1, +1 through −4, +4 along the edge. The search stops when the winner falls inside the current ring. X reaches ±12 and Y reaches ±10. At |X| above 10, |Y| is at most 8. The integer node search is a preliminary estimate. Final tile scoring uses all valid positions.

**Reference for selection.** The encoder interpolates the displacement of the four surrounding grid nodes with integer weights totaling 1,024. For weighted sum S, the preliminary reference position in thirty-seconds of a pixel is 32 times the native coordinate plus floor((S+16)/32), clamped to the valid extent. Bilinear sample interpolation adds 512 before dividing by 1,024. This plane supplies the reference and map comparisons below.

**Motion cost estimate.** The encoder prices the integer grid with the calibrated nine-bit node labels in Motion.hpp. It charges one byte plus the shorter of the packed and level-1 zlib lengths. The length estimate influences reference selection. Only the final selected tile vectors enter the file. The reader does not need the grid or a zlib field decoder.

The luma tile map covers 16 × 16 native pixels per tile, with partial tiles at the right and bottom edges. A set bit selects motion compensation. A clear bit selects spatial prediction.

1. Compute the spatial reference cost per tile using a table with 256 entries for byte samples or 1,024 for ten-bit samples for absolute error a. Its entry is round(256×log2(1+2a)).
2. For each temporal alternative, start with the spatial score and subtract temporal error costs. The running gain only decreases. A gain below 16×pixel_count cannot qualify for either the close list or the coarse temporal map. Check that condition at row boundaries. Equality continues.
3. Mark temporal when the final gain exceeds 32×pixel_count. Record close contenders for inclusive gains from 16×pixel_count through 64×pixel_count. In units of the coarse estimate, the selection threshold is one eighth bit per pixel. Only coarse temporal winners add gain to the reference score.
4. Charge 2,048 coarse units per estimated byte. Mode 5 pays the map and its four-byte length. Mode 6 also pays the grid estimate and a four-byte length. Keep two reference finalists. The spatial-only starting candidate has zero gain.
5. If the finalists are within width×height coarse units, compare detailed costs on tiles where the predicted pixels differ. Both alternatives see the same incoming unrestricted luma model. Charge their packet-length difference, retain the earlier winner on a tie, and use the result to select the reference.
6. Reprice the winner’s close tiles using the existing detailed model and the change in run cost. Flip only on strict gain. Remeasure any changed map. For mode 6, refine the displacements of the selected tiles before writing the luma packets.

**Map vocabulary.** Tag 0 sends one literal bit per tile. Tags 1–7 encode alternating row runs with Rice parameter k=tag−1. Each row starts with its first bit value. Length minus one has a bound derived from the remaining columns. At maximum quotient the stop bit is inferred, and the remaining range determines the suffix width. The encoder prices all seven parameters. Literal wins an equal-length tie, and among winning run forms the first strictly shortest one survives. Padding must be zero.

Detailed tile and reference pricing uses pooled first-plane probabilities. The encoder keeps these estimates separate from the probability subdivisions used for final coding. In particular, the tile estimate uses native zero gradients and horizontal and vertical activity. Final coding uses compensated gradients in temporal interiors, the four immediate flag combinations and the video activity bands described in section 8. Both pricing and emission use the compensated sign key on temporal interiors. They train distinct sign counts. The decoder follows the transmitted instructions without repeating the reference search or tile pricing.

**Secondary planes.** Each eligible plane beyond the first uses its own dimensions and 16 × 16 tile coordinates. Compute spatial and same-position scores as in steps 1–3. Keep the map only if the gain strictly exceeds 2,048 times its byte length including the four-byte prefix. The encoder omits the close-tile list and detailed repricing on these planes. An absent map selects spatial prediction everywhere on that plane. Both sides use the compensated gradient key on temporal interiors. No chroma vector grid is transmitted.

### Selection and reconstruction

The encoder’s preliminary grid, scores and alternative maps are temporary. Once a map is final, a decoder needs only its selected reference mode, final displacement corrections and the causal samples used in prediction. The integer grid price can therefore affect the winning mode without appearing as a field in the file.

### Final motion and field syntax

The selected mode 6 map is fixed for refinement. Use one vector per set bit in raster order. For a tile of valid size a by b starting at x,y, take the grid seed at x + floor(a/2), y + floor(b/2). Convert each bilinear grid sum S into quarter pixels by floor((S+128)/256). Replicate the last grid node at its outer edge.

Score that seed, then visit the eight surrounding positions at steps 4, 2 and 1 quarter units. Each step uses the center at its start and visits offsets in increasing y, then increasing x. Strictly smaller sums of absolute sample differences win. All 256 sample positions count on a full tile. A partial tile uses every valid position. Stop a losing candidate at a row boundary when it can only tie or lose. An exact match needs no more search.

Both endpoints clamp 4x + dx and 4y + dy to the picture in quarter units. Divide each by four to obtain the top-left sample and remainders u and v. The four integer weights are (4−u)(4−v), u(4−v), (4−u)v and uv. Replicate the image edge, add 8 to the weighted sum and divide by 16 with integer truncation. Clear map positions retain the preceding frame’s unshifted samples for neighbouring reference reads.

The vector packet precedes the map. Read its bounded length and payload, read the map, then decode one signed X correction followed by one signed Y correction for each set tile. Predict each axis from previously restored selected neighbours. Take left, above and above-right when available, substituting above-left for a missing above-right. With zero, one, two or three available neighbours, use zero, the single component, the mean truncated toward zero or the median respectively.

Each field starts a new byte range packet and two independent banks of equal-odds probabilities. For correction d, set m = |d| + 1 and k = floor(log2(m)). Send k one bits followed by zero, with a separate probability for each position. Send the k lower bits of m from high to low with probabilities indexed by bit position. Send a sign bit only for nonzero d, with one meaning negative. Restore the predicted value plus d before narrowing. Video X and Y are bounded by ±55 and ±47 quarter units. Native scan axes are bounded by ±1. Reject out-of-range displacements and require exact range termination. Each retained tile entry occupies two bytes in memory. The vector packet limit is five bytes plus 56 per video tile or 16 per native scan tile, derived from the maximum number of binary decisions and two byte shifts per decision.

### Video frame commands

Each frame starts with one command byte. At group entry it must be exactly 128. On later frames bit 7 is clear. Bits 0–2 select luma mode 0, 5 or 6. Values 1–4 and 7 are invalid. Bit 3 indicates a map for plane 1, bit 4 for plane 2 and bit 5 for plane 3 if present. A bit naming an absent plane is invalid. Bit 6 is reserved and must be zero. Layouts without video motion support require a zero continuation command.

After the command and frame metadata, read the vector field for mode 6 only. Read a first-plane map in modes 5 and 6. Then read each indicated secondary map in ascending plane order. Each field and map has a four-byte little-endian length. Value packets follow in plane order. For example, a three-plane frame with command 29 uses luma mode 5, no field, and three maps. Command 30 adds a luma field before those maps. Neither command changes the stored dimensions or sample precision.

<a id="s6"></a>

## 6. Native-word prediction and storage

**Shared video policy.** QQ016 uses the same luma motion syntax as QB016 with ten magnitude orders, 16-bit storage and an upper prediction bound of 1,023. Each chroma plane may independently use a previous-frame map. Orders 8 and 9 start at equal odds and have no fitted tie adjustment. Prediction differences, corrected sums, interpolation and scoring remain wide.

**Precision at group entry.** For yuv420p10le only, test all stored words across all planes for membership in the set 0, 4, 8, …, 1,020. Stop on the first word with any bit from mask 0xFC03 set. If all qualify, signal storage mode 2 and use the byte video routine on words divided by four. Every prediction and history uses those byte values. The decoder multiplies by four only for native output. No rounding occurs. Any set low bit or upper storage bit disqualifies the entire group. If the group fails this test, use the ten-bit routine with base mode 0 for clean storage or base mode 1 when upper bits must be recorded. Adding the gradient flag produces byte 4 or 5 respectively. Recognition of these layouts does not imply native word prediction for packed, big-endian or other wide pixel formats.

**Group gradient scale.** For a native ten-bit group, encode the opening luma plane at the ordinary and four-level gradient scales. Compare the combined zero and nonzero packet lengths. A strict saving selects the four-level scale and retains its probability history. Otherwise retain the ordinary result. Bit 2 of the storage byte signals the winning scale. The bit affects only the luma gradient and activity classes. All sample values and errors retain their full precision. Shifted-byte groups skip this comparison.

**Native depth.** The opening command is 128 for native words or 192 for a spatial palette. Later native frames carry command 0 for spatial or 2 for quarter-pixel prediction on selected tiles. Command 2 carries a length-prefixed vector packet and then a length-prefixed tile map after the metadata. Palette continuations infer the spatial command and omit that byte.

On temporal tiles add the median of causal reference differences to the selected reference and clamp to the native sample range. Each plane carries a zero packet followed by an error packet. A ten-bit group with nonzero upper bits has a third packet per plane, either empty or one byte per sample in raster order. Each byte is in 0–63. Restore these upper bits after reconstructing the ten-bit values.

For a ten-bit example, storage word 0x8401 contains native prediction value 1 and upper-six-bit value 33. A plane with nonzero upper bits stores that upper value along with those for its other samples. Restoration computes `sample | (upper << 10)`. A completely clean group omits the padding role for every plane and frame.

**Native 16-bit selection.** The encoder compares the spatial median with the corrected same-position value of the preceding slice. In each 16 × 16 tile an exact hit costs zero and a miss costs one plus twice the bit width of its absolute error. Ties stay spatial. Use command 2 only when the estimated positive gains exceed eight times the combined byte lengths of the zero-grid estimate, map and both four-byte lengths. The zero-grid estimate is computed once per native group of two or more frames.

**Local scan search.** Start each selected tile at zero displacement. Score zero and its eight immediate quarter-pixel neighbours using the full tile rule in section 5. Skip the integer grid search and the one- and half-pixel steps. Keep the same vector predictor and packet representation with one-quarter-pixel limits. The palette path performs no motion search, emits no field or map and retains no preceding plane. The ordinary palette admission rule applies to all inputs.

### Ten-bit storage byte

| Byte | Value path | Upper-bit role | Luma gradient scale |
|---:|---|---|---|
| 0 | Native | Omitted | Ordinary |
| 1 | Native | Present | Ordinary |
| 2 | Exact shift by two | Omitted | Byte |
| 4 | Native | Omitted | Four levels |
| 5 | Native | Present | Four levels |

The width of the storage word does not change the number of spatial positions. One ten-bit luma word contributes one prediction and one reconstructed word. The shifted mode requires the entire group to qualify, including all chroma words.

<a id="s7"></a>

## 7. Reversible grayscale palettes

QD016 uses compact Format 50 framing and admits at most 4,096 ascending native words per palette. For palette-coded groups the zero/nonzero model selects one of four activity contexts using twice the indicator for predicted palette index zero plus the indicator that the two preceding indices on the same row match. The latter indicator is zero in the first two columns. Dense groups retain native-word coding. The actual list length determines the prediction and error bound.

The current encoder collects distinct words once per group. It admits up to 1,024 levels directly and stops at the 4,097th distinct value. Between 1,025 and 4,096 inclusive, the encoder uses a deterministic cost estimate. For each frame, sample one complete 16x16 tile from each of up to eight equal tile-index strata (including partial edge tiles). Estimate residual cost as twice the bit width of the absolute error, with exact hits contributing zero. Compare palette-index spatial prediction with the cheaper native spatial or same-position motion-compensated prediction per tile. Extrapolate each estimated difference by its stratum size. Use the palette only when the estimated saving exceeds the delta-coded declaration and its four-byte length prefix. The screen uses estimated symbol costs and zero displacement. It does not run motion search or trial entropy encoding. Dense or rejected groups use ordinary native prediction.

A palette group starts with command 192. Immediately after frame metadata comes a length-prefixed list of unsigned differences from the preceding level (initially zero), each encoded as a canonical little-endian base-128 integer. Only the first difference can be zero. Every following frame in this palette group has an implicit zero command and emits no command byte. Its metadata still follows the group metadata mode. Code zero-based indices in ordinary raster order with the spatial median and adaptive luma model, bounded by the last index. Restore the native word by indexing the list. One-level groups infer all indices. A native group starts with command 128. Groups start fresh and are independently decodable.

For a group rejected by the palette screen, selection returns to the native-word tile score described in section 6.

For example, native levels 0, 1000 and 1005 become ranks 0, 1 and 2. Predicting rank 1 for a sample of rank 2 produces error +1. Decoding that error restores rank 2, then the table returns exactly 1005. A group with 457 levels has a maximum coded rank of 456. Increasing the reader ceiling to 4,096 leaves that group’s prediction and error bounds at 456.

### Index example

For sorted levels [0, 1000, 1002, 4095], the transmitted deltas are [0, 1000, 2, 3093]. An input row [1002, 1000, 1002] becomes [2, 1, 2] with upper bound three. Summing the deltas and indexing that table recovers each original word. In the extreme case of one level, the table determines every sample. A group with 457 levels uses the interval 0–456 even though the admission ceiling is 4,096.

<a id="s8"></a>

## 8. Raster prediction, zero decisions and nonzero errors

Let L, T, D and R denote reconstructed left, above, upper-left and above-right samples. The interior spatial predictor is clamp(L+T−D, min(L,T), max(L,T)). At the top edge use left, at the left edge use above, and at the top-left corner use zero. An unavailable above-right sample at the right boundary uses above for the gradient calculation.

On a temporal tile, subtract the selected reference from each available causal neighbour. Apply the same median rule to the differences, add the result to the current reference, and clamp to the legal sample range. Encode the signed difference between the observed sample and that prediction. The decoder reconstructs the sample by addition.

For example, L=100, T=104 and D=102 yield a spatial prediction of 102. An actual 103 costs one nonzero decision plus whatever magnitude/sign decisions remain legal. A better zero probability can reduce bytes without changing that prediction. Conversely, a predictor with more exact hits can still lose if its remaining symbols become more expensive.

### Gradient keys and zero decisions

A zero packet records whether the prediction missed. A zero bit means the sample equals its prediction. A one bit tells the reader to consume the next bounded error. When the legal range contains just one value, the hit is inferred, no probability is updated, and the history records an exact hit. The two packets can be produced separately. Decoding interleaves them in sample order.

At an interior position form the signed differences R−T, T−D and D−L. On a temporal tile in any plane, subtract that plane’s selected reference at each neighbour’s position before forming these gradients. Retain signed precision until quantization. The compensated key applies to all three tasks at that position, including sign coding.

| Direction | Class 0 | Class 1 | Class 2 | Class 3 | Class 4 |
|---|---:|---:|---:|---:|---:|
| R−T, absolute | 0 | 1 | 2–5 | 6–23 | ≥24 |
| T−D or D−L, absolute | 0 | 1 | 2–3 | 4–11 | ≥12 |

For native ten-bit luma with the four-level scale enabled, divide each absolute gradient by four with integer truncation before applying these classes. Restore the original sign after classification. Horizontal and vertical activity then use 16 native levels instead of four. The gradient lookup retains compensated differences through ±2,046. The grayscale lookup saturates at ±510, well beyond the last class boundary.

Restore the difference sign on each class to obtain q1, q2 and q3. The signed key K is 81q1 + 9q2 + q3. At the top or left boundary use 365 + [x > 0] + 2[y > 0]. Brackets evaluate to one for true and zero otherwise. Magnitude and sign banks use the absolute key. The first-plane hit model coarsens q1 to sign(q1) × (1 + [abs(q1) ≥ 3]) before combining the three classes and taking the absolute value. At boundaries its index is 203 + K − 365.

Let Lm and Tm indicate a miss at left and above. Let F = 2Tm + Lm. Missing history entries are zero. D2 counts misses at upper-left and upper-right. D4 adds the two-left and two-above positions. The horizontal activity test compares left against two-left. The vertical test compares above against two-above. Both use an absolute difference of at least four native levels, or sixteen for scaled ten-bit luma. Unavailable comparisons give zero, except on the second row where the vertical test uses above-right and above when both exist.

- The ordinary first-plane activity is twice horizontal plus vertical. When F is zero, use twice vertical plus column parity instead. Palette groups always use twice the indicator for a predicted rank of zero plus the indicator for two equal preceding ranks in the row.
- The first-plane base index is ((coarse key + 207 × activity) × 4 + F) × 5 + D4.
- The other planes use ((abs(K) × 4 + 2 × row parity + column parity) × 4 + F) × 3 + D2. Each plane has independent probabilities.

### Recent misses in video planes

The byte and ten-bit paths retain the hit or miss outcomes for up to eight preceding samples on the current row and eight earlier samples in the same column. One byte per column and one running byte for the current row suffice. Read the column before shifting in the next outcome. Reset the running byte at the left edge and the histories at each new plane image.

Let A be the number of misses across those two histories. On the first plane, calculate S = A − D4 − 2(Lm + Tm). This discounts positions the base context already distinguishes. Use the following bands within each base context.

| Plane | Band 0 | Band 1 | Band 2 |
|---|---|---|---|
| First | S ≤ 0 | S = 1–5 | S ≥ 6 |
| Other | A = 0 | A = 1–3 | A ≥ 4 |

For example, A = 10 with one immediate miss and two D4 misses gives S = 6. The next decision uses the third probability at the same base index. The decoder derives the band before it reads the current bit. Only the 16-bit depth path uses the base zero model directly.

### Coding a known miss

For prediction P and inclusive ceiling U, the negative and positive room are P and U−P. Let M be the larger room. The legal absolute error m lies between 1 and M. Start at order e = 0 and ask whether m reaches T = 2^(e+1) while T ≤ M. A yes advances e. A no ends the threshold sequence. No bit is emitted when the bound already rules out the next threshold.

| Decision | Context within the absolute gradient key |
|---|---|
| First plane, T = 2 | Spatial or temporal mode and the larger left/above error class. Both video paths further distinguish A ≥ 8. |
| First plane, T = 4 | Larger left/above error class. |
| First plane, T ≥ 8, and every threshold on other planes | One of three classes for the larger absolute neighbour error N, namely N < T, T ≤ N < 2T, or N ≥ 2T. |

The early classes are 0, 1, 2–3 and ≥4. Each column stores the bit width of the absolute prediction error. This makes both the early classes and the later threshold comparisons available from the same row. The first-plane decoder uses the main slots for the quieter spatial case. The video writer maintains separate coding slots while continuing to update pooled probabilities for detailed tile pricing. Depth selection uses its own deterministic tile score.

After the last threshold, start at 2^e. Visit suffix weights from 2^(e−1) down to one. Skip a weight if adding it to the current partial value would exceed M. Otherwise read one bit from the absolute-key and suffix-position bank. A set bit adds the weight. For example, if M = 5 and the magnitude has reached four, the weight two is impossible. Only the last bit separates four from five.

### Error direction and sign

Infer the sign when the magnitude fits on only one side of P. Otherwise use a sign context with the current absolute key and order. Write l and t for the signs of the reconstructed left and above errors, each in {−1, 0, +1}. Define direction as −1 for negative K and +1 otherwise. The sign slot is 4 + direction × (l + 3t). These nine slots distinguish the two neighbours independently and share mirrored gradient situations.

The label is one when the actual error is negative, inverted if the expected direction is negative. On the first plane, two matching nonzero neighbour signs establish that direction. In every other case use the gradient direction. A spatial first-plane interior with L = T, D different from L and P = L uses the fitted odds from TieOdds.hpp for orders below eight. The index is 2 × (8 × abs(K) + e) plus the indicator for matching nonzero signs. With odds W, underlying counts z and o give the temporary zero count round(1023 × 65536z / (65536z + Wo)), clamped to 1–1022. The other count completes the total of 1,023. Unity odds use the original pair directly. Only the underlying pair keeps the observed label for subsequent samples.

### Starting probabilities and updates

Each component begins a group with independent integer count pairs. Priors.hpp supplies packed high-nibble zero counts and low-nibble one counts. The zero banks come first, then exponent, suffix and sign priors for orders 0–7 per key, then the first-plane early-magnitude priors. Higher orders begin at 1 and 1. The two matching-sign slots 0 and 8 on the first plane start from the shared-sign priors. All three later magnitude bands begin from the same exponent prior for their key and order. Busy and quiet first-decision histories have identical starts. Zero bands inherit the same base prior.

For first-plane zero indices with F = 0, initialize the two parity cases from the same odds. Combine the two original horizontal cases at the specified vertical activity. Round the resulting zero frequency to a total of 16, limiting the zero count to 1–15. All other initial base counts are taken directly from the tables. The exact integer expressions are in detail/spatial/Values.hpp.

For each coded decision increment the selected count. At a total of 1,024, replace each count c by floor((c+1)/2). First-plane hit decisions and the first two magnitude thresholds on any plane shorten at 256 using the same rounding. Suffix and sign counts use the ordinary limit. Probability histories persist across frames within the group. Range state restarts with each packet.

### Byte range coding and termination

Use a 32-bit width initially 4,294,967,295 and a 64-bit low accumulator initially zero. Before a decision the width is at least 2^24. The exact split is floor(width × z / (z + o)). Both directions compute this quotient with an upward-rounded 64-bit reciprocal and a double-width product. Both outcomes have positive width. The implementation is in VHENG_Entropy.hpp and IntervalSplit.hpp.

| Operation | Zero | One |
|---|---|---|
| Encoder | Set width to split | Add split to low and subtract split from width |
| Decoder | If code < split, set width to split | Otherwise subtract split from code and width |

While width is below 2^24, shift it left by eight. For each shift the encoder advances its carry cache once. The decoder shifts its code left by eight, discards the old high byte and inserts the next packet byte. The decoder starts by requiring an initial zero byte, then loads four bytes in most-significant-first order as its initial code. It rejects an initial code outside the interval.

The encoder starts with cached byte zero and no deferred bytes. On an advance, take the low 32 bits B and the carry above them. If B is below 0xFF000000 or a carry is present, emit the cached byte plus carry and resolve deferred bytes to 0x00 with carry or 0xFF without it. Cache the high byte of B. Otherwise defer one more byte. Retain the low 32 bits of B shifted left eight.

At end of packet advance five more times to resolve the low endpoint. An empty decision sequence produces five zero bytes. A complete decoder must consume the entire packet and finish with code zero. It rejects early exhaustion, extra bytes and an unresolved endpoint. Group lengths and these consistency checks do not authenticate an archive. Verify a native hash when integrity matters.

<a id="s9"></a>

## 9. Archive grammar and group indexing

| File header field, in order | Bytes | Interpretation |
|---|---:|---|
| Signature and version | 5 + 1 | ASCII stream revision and binary version 50. |
| Width, height | 4 + 4 | Picture dimensions. |
| Pixel format | 1 + N | Length N followed by N bytes of FFmpeg format name. |
| Source time base | 4 + 4 | Numerator followed by denominator. |
| Frame count | 8 | Determines group count and population of the final group. |

Each group begins with an unsigned little-endian eight-byte count of the bytes following that count through the end of this group. The number of groups is ceiling(frame count / 48). Only the final group can be short. No end marker follows the final group.

QQ016 group bodies start with a storage byte. Bits 0–1 specify clean native storage (0), native storage with upper-bit roles (1) or shifted bytes (2). Bit 2 selects scaled luma gradients in native groups only. Exactly 0, 1, 2, 4 and 5 are legal. QB016 and QD016 start directly with length-width selectors. Each role gets two bits, least-significant role first. A role identifies the plane and packet type. Its code specifies the smallest byte width of its largest packet minus one. Widths range from one through four bytes. Unused high selector bits must be zero. The last packet in each group fills the remaining bytes. Other packets carry little-endian lengths of the selected width. Vectors, maps and palette declarations use separate four-byte lengths.

The writer retains the completed packet buffers, measures their sizes and publishes each group in order directly to the archive. The reader records the group spans from the length fields and enforces each span while reconstructing its frames.

One selector byte immediately follows the opening command of each group. Mode 0 supplies a literal 48-byte record for every frame, including frames with an inferred command. Mode 1 supplies the opening record alone. Later frames inherit duration and all eight metadata words and add duration to the previous signed timestamp. Overflow is invalid. The encoder checks all fields across the complete group before selecting mode 1.

The 48-byte metadata record contains signed 64-bit timestamp and duration, followed by eight 32-bit fields covering color range, color primaries, transfer characteristic, matrix, chroma location, sample-aspect numerator and denominator, and interlace flags. In a palette continuation, there is no intervening command byte, so a literal metadata record begins immediately at the frame boundary.

**Worked packet layout.** A clean ten-bit group has six roles in the order Y zero, Y error, Cb zero, Cb error, Cr zero, Cr error. It uses two selector bytes at the group start. With storage mode 1 there are nine roles and three selector bytes, with a padding role directly after the error packet of each plane. A clean plane inside such a group still has an empty padding role. Only the final role of the final frame derives its length from the group boundary. A reader that omits every clean plane’s length would lose alignment.

### Group extent example

The first group starts at offset 31 + N, where N is the pixel format name length in bytes. For `yuv420p10le` the length is 11, so the first group’s length field starts at offset 42. If its unsigned value is S, the next group begins at offset 50 + S. The reader first bounds S against the file extent. Each ordinary packet consumes part of that bounded interval. The final value packet receives the remainder. In a 49-frame stream the procedure then repeats for a single opening frame.

<a id="s10"></a>

## 10. Parallel reconstruction, throughput and memory

The reader locates group starts by skipping each length-delimited group. Each decoding lane owns a group at a time, restores its frames in order, and writes the native planes to their assigned positions in a temporary output file. All lanes join before publication. A malformed packet or a cancellation discards the temporary output.

The group limit is the smaller of the archive's group count and the count of eligible physical cores reported by Windows. Hardware threads on the same core share one group slot. Performance and efficiency cores both contribute. Plane helpers use remaining logical processor capacity within this budget. If topology cannot be queried, decoding uses one lane.

Both writer and reader use physical cores as the group budget. Eight eligible cores with sixteen hardware threads can run eight groups when enough groups exist. A 96-frame input supplies only two. Helpers can process motion bands, independent planes and ordered luma error symbols. The video error helper uses two bounded buffers. A single adaptive stream still consumes its symbols in order. Each luma buffer covers at most eight rows of miss records. At six bytes each for byte samples and eight bytes each for ten-bit samples, the maximum logical payload in both buffers together is 96 or 128 times the plane width in bytes, respectively. Each record carries the gradient context, magnitude, legal limit, packed neighbour order and sign slot, and flags. The helper consumes records in order and drains before packet termination.

For even-sized eight-bit 4:2:0, native input occupies 1.5 × width × height bytes per frame. A full 48-frame group is about 142 MiB at 1080p or 2.22 GiB at 7680×4320. Ten-bit 4:2:0 doubles this byte inventory at the same size. References, warp buffers, model state and unpublished packets add to the live working set. These calculations describe native input capacity. Measure process memory independently.

Indexing validates the group extent. Packet reconstruction additionally checks role lengths, legal commands and references, bounded symbols, palette deltas and upper storage bits. A successful parse cannot detect every possible change to otherwise legal image data. Compare native hashes for an integrity or reproducibility test.
 
### Scheduling and publication

The encoder collects frames in source order and moves complete groups into independent tasks. Reaching the group limit causes it to publish the oldest pending result before admitting another group. End of input triggers the last partial group and drains the queue in order. Until publication, later results may retain their compressed packets.

Windows CPU sets and process restrictions determine the eligible physical core count. In decoding, let G be the number of groups, C the eligible physical cores and T the logical processors reported for the process. The reader uses L = min(G, C) group lanes. Each lane can use min(plane count − 1, floor(T / L) − 1) additional plane workers. A single-plane image therefore needs no plane workers.

Encoding can overlap secondary planes with the first plane. For H hardware threads reported by the C++ runtime, the motion band pool is enabled above six and can use H − 6 workers. A borrowing task can claim an unused reserved role and process still-unclaimed bands until the six-role allowance is occupied. Jobs drain before their inputs are recycled. The physical-core limit controls groups. The source decoder, motion workers, plane tasks and luma helper have distinct lifetimes.

The command-line application refuses an existing output. It writes a temporary file beside the intended destination and publishes a completed result. Leave enough storage for the output, including a complete raw sequence on restore. On error, inspect the return code and diagnostic before retrying with an unused destination.

<a id="s11"></a>

## 11. Development and release verification

### Development record

The original temporal design used movable rectangles to reduce local ranges and searched subdivisions to predict their samples. Later studies separated ownership, spatial prediction and entropy coding. The resulting full-plane median control reduced the amount of geometry that earned its declaration and preparation cost. RC4 uses a fixed tile map to identify prediction choices. It has no rectangle discovery pass or rectangle declarations.

The development cycle compared complete files, with exact reconstruction as an acceptance criterion. Trials that changed only coding costs could reuse recorded decisions. Changes to selection required complete encodes because a different winner changes the following probability state. Experiments first isolated a mechanism and then measured the combined path, retaining strict 48-frame boundaries in the current release.

| Decision | Evidence or constraint | RC4 implementation |
|---|---|---|
| Sample precision | A high and low byte share a spatial position. Bytewise prediction loses the native numeric ordering. | Select a native routine up front for ten-bit 4:2:0 and sixteen-bit gray. |
| Reference choice | More reference searches add warps, map comparisons and reference storage. | The previous frame is the sole inter-frame reference. Group entry is spatial. |
| Motion precision | Large improvements on video required accurate ranking within a chosen tile. | Evaluate all valid pixels at integer, half and quarter steps during final refinement. |
| Scan motion | Consecutive slices can have useful same-position structure. | Compare spatial and corrected same-position costs, then search only immediate quarter positions on accepted native tiles. |
| Palette admission | A sparse set of stored values can have wide numeric gaps. | Code the sorted table and bounded ranks when the group qualifies. Restore by direct indexing. |
| Group overhead | Some commands, lengths and metadata follow from earlier fields. | Infer palette continuation commands, the final packet length and regular metadata. |
| Working set | A coordinator may have to wait for an earlier group to publish. | Limit concurrent groups by physical cores and bound ordered error buffers. |

### Verification procedure

1. Identify the executable by SHA-256 and confirm the archive signature together with version 50.
2. Verify pixel format, dimensions, frame count and raw byte length before comparing encoders. Use the same native sequence for each method.
3. Check the bundled 49-frame sample across a group boundary. The archive hash tests the specific byte representation. The reconstructed hash tests sample identity.
4. Exercise both palette and native groups, altered upper storage bits, partial groups and invalid packet lengths. Require a failure on the malformed fixtures.
5. Compare every timed decode with the source length and SHA-256. Keep file size, encode time and decode time separate. Confirm repeated archive hashes before combining timings.

The PowerShell checks run against the review executable when `-CompileChecks` is selected. The independent Python check uses a separate integer implementation to verify the range coding operation. A successful build alone establishes neither archive compatibility nor exact reconstruction.

### Source map

The entries below are relative to the source distribution. Files listed by basename under `detail/spatial` share that directory.

| Location | Responsibility |
|---|---|
| `VHENG_UI.cpp` | Command line, batch settings, input review and error reporting. |
| `VHENG_Spatial.hpp` and `VHENG_Spatial.cpp` | Codec entry points, layout dispatch, group scheduling and publication. |
| `detail/spatial/Source.hpp` | FFmpeg input, raw configuration and frame extraction. |
| `ProcessorCapacity.hpp`, `MotionRows.hpp`, `BorrowRoles.hpp` | Topology, row scheduling and helper accounting. |
| `Motion.hpp` and `TilePrice.hpp` | Reference candidates, coarse estimates and detailed tile comparisons. |
| `QuarterMotion.hpp` and `TileMap.hpp` | Tile refinement, displacement corrections and map coding. |
| `NativeGroup.inc` | Native grayscale groups, palettes and reconstruction. |
| `Values.hpp`, `Priors.hpp`, `TieOdds.hpp` | Value contexts, probability initialization and sign adjustments. |
| `ErrorHelper.hpp` | Bounded ordered error coding. |
| `VHENG_Entropy.hpp` and `IntervalSplit.hpp` | Range coding and interval arithmetic. |
| `checks/format50_roundtrip.ps1` and `checks/range-check.py` | Integration checks and independent arithmetic checks. |

### Release compatibility

RC4 identifies the accepted grammars by signature. Preserve the executable, runtime dependencies, package manifest, codec revision and sample hashes with any long-term test collection. Keep an earlier reader for recordings that use an earlier signature.

<a id="s12"></a>

## 12. Benchmark protocol and interpretation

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

<a id="s13"></a>

## 13. Verified results and comparison graphs

### Complete sizes by class

| Input class | Files | RC4 bytes | FFV1 bytes | Saving | x264 bytes | Saving |
|---|---:|---:|---:|---:|---:|---:|
| 8-bit 4:2:0 | 11 | 779,377,770 | 830,478,304 | 6.15% | 901,758,751 | 13.57% |
| 8-bit 4:4:4 | 10 | 633,690,648 | 697,614,185 | 9.16% | 890,053,245 | 28.80% |
| 10-bit 4:2:0 | 7 | 323,808,474 | 354,545,532 | 8.67% | 339,956,528 | 4.75% |
| 16-bit gray | 7 | 303,614,076 | 344,283,305 | 11.81% | — | — |


Savings use the reference in the column immediately to the left. The final row omits x264 because the test inputs are full grayscale storage words.

### Sum of per-input encode and decode seconds

| Input class | RC4 E / D | FFV1 E / D | x264 E / D |
|---|---:|---:|---:|
| 8-bit 4:2:0 | 52.72 / 51.55 | 28.91 / 19.79 | 26.31 / 9.79 |
| 8-bit 4:4:4 | 47.04 / 46.33 | 23.55 / 20.89 | 27.08 / 10.22 |
| 10-bit 4:2:0 | 17.99 / 17.72 | 6.76 / 5.62 | 7.22 / 4.06 |
| 16-bit gray | 8.68 / 8.41 | 7.25 / 4.72 | — |


E and D indicate encode and decode. Times are summed across inputs after taking the median for each repeated input.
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

### 13.1 8-bit 4:2:0 video, set 1

Test Video 1 contains 398 frames. It provides nine groups to the scheduler. Each 96-frame sequence provides two. Bars start at zero and are scaled within each input and metric.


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

### 13.2 8-bit 4:2:0 video, set 2

Each source has 96 frames. Luma uses full resolution. Each chroma plane has half the width and half the height. Bars start at zero and are scaled within each input and metric.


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

### 13.3 8-bit 4:4:4 video, set 1

The three planes have equal dimensions. Source values can differ between the two sampling formats even for a shared title. Bars start at zero and are scaled within each input and metric.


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

### 13.4 8-bit 4:4:4 video, set 2

The comparison uses the native 4:4:4 files. No chroma resampling was applied. Bars start at zero and are scaled within each input and metric.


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

### 13.5 10-bit 4:2:0 video

DrivingPOV and RollerCoaster use 130 frames each. MeridianShore uses 49 frames. Bear is a decoded HEVC sequence. Bars start at zero and are scaled within each input and metric.


![10-bit 4:2:0 video with complete sizes and elapsed times](figures/video-10.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| DrivingPOV | 4,921,699 | 73,127,049 | 33,285,863 | 198,396 | 3.22 |
| RollerCoaster | 6,973,680 | 57,942,112 | 30,832,604 | 193,399 | 3.75 |
| MeridianShore | 4,321,012 | 56,220,026 | 17,781,465 | 88,809 | 3.89 |
| Bear | 7,879,325 | 14,903,269 | 8,318,620 | 189,735 | 7.25 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

### 13.6 10-bit conformance inputs

These short or low-resolution HEVC conformance inputs test native ten-bit processing. Process startup can dominate the shortest timings. Bars start at zero and are scaled within each input and metric.


![10-bit conformance inputs with complete sizes and elapsed times](figures/test-10.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| WP | 1,874,181 | 2,316,457 | 577,559 | 32,749 | 15.97 |
| WPP | 313,231 | 1,000,676 | 334,490 | 3,788 | 8.70 |
| DBLK | 9,509 | 122,358 | 45,785 | 628 | 3.41 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

### 13.7 16-bit gray volumes and depth

CT Head and MR Brain use native words throughout. All 13 Freiburg groups use a reversible sorted palette. Bars start at zero and are scaled within each input and metric.


![16-bit gray volumes and depth with complete sizes and elapsed times](figures/gray-16.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| CT Head | 205,685 | 3,970,275 | 0 | 9,592 | 3.54 |
| MR Brain | 72,872 | 5,778,921 | 0 | 1,138 | 2.44 |
| Freiburg Desk | 13,146,939 | 5,281,948 | 0 | 9,699 | 19.83 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

### 13.8 16-bit independent volumes

Chest CT and CT colonography use native words. Brain MRI and breast MRI contain both native and palette groups. Each image corresponds to one slice. Bars start at zero and are scaled within each input and metric.


![16-bit independent volumes with complete sizes and elapsed times](figures/volume-16.svg)


### RC4 packet bytes

| Input | Zero | Error | Chroma | Other | Ratio |
|---|---:|---:|---:|---:|---:|
| Chest CT | 2,485,885 | 81,737,591 | 0 | 221,911 | 3.06 |
| CT colonography | 2,829,081 | 83,701,280 | 0 | 106,262 | 2.61 |
| Brain MRI | 5,878,010 | 79,470,420 | 0 | 70,023 | 3.21 |
| Breast MRI | 2,459,474 | 16,140,635 | 0 | 36,435 | 8.40 |

Zero and error cover luma or grayscale samples. Chroma combines both color planes. Other includes framing, motion and restoration tables. Ratio is raw bytes divided by archive bytes.

### 13.9 Archive composition

The upper bar divides one complete RC4 file by packet role. Zero packets record whether each prediction was exact. Error packets describe the signed differences for misses. Cb and Cr combine both roles on the chroma planes. Framing includes metadata and value lengths. Field, map and palette totals include their four-byte lengths.

The lower trace plots each frame’s bytes in storage order. Shading alternates at each 48-frame boundary. Each trace uses its own vertical scale. Frame totals exclude the file and group prefixes. A group’s palette is charged to its opening frame.


![Archive composition in bytes and frame payloads in source order](figures/archive-components.svg)


### 13.10 Supplemental reference measurements

The external measurements below are earlier, single-run reference results on the same input hashes. RC4 results use the current executable and three runs. Each JPEG XL comparison uses lossless effort 9. CT Head and MR Brain use one image per slice in a stored ZIP. Freiburg uses sorted indices and full restoration tables in both reference workflows. Packaging and rank conversion are included. The tests were run separately, so time comparisons are indicative. These references are excluded from the primary totals.


![Supplemental lossless reference measurements](figures/external.svg)


The two Freiburg reference workflows share a 6,539-byte rank table cost. The FFV1 workflow uses 10-bit indices. The JPEG XL workflow uses 16-bit indices. Each measurement includes restoration of the native values. The benchmark record contains exact cross-checks and wrapper sizes.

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
