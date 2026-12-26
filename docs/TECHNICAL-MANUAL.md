# VHENG · Technical manual

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

## Contents

- [1. Release identity and reconstruction contract](#1-release-identity-and-reconstruction-contract)
- [2. Building and operating VHENG](#2-building-and-operating-vheng)
- [3. Ingest and upfront dispatch](#3-ingest-and-upfront-dispatch)
- [4. Pipeline and ownership](#4-pipeline-and-ownership)
- [5. Video motion search and tile selection](#5-video-motion-search-and-tile-selection)
- [6. Native-word prediction and storage](#6-native-word-prediction-and-storage)
- [7. Reversible grayscale palettes](#7-reversible-grayscale-palettes)
- [8. Raster prediction, zero decisions and nonzero errors](#8-raster-prediction-zero-decisions-and-nonzero-errors)
- [9. Archive grammar and group indexing](#9-archive-grammar-and-group-indexing)
- [10. Parallel reconstruction, throughput and memory](#10-parallel-reconstruction-throughput-and-memory)
- [11. Development cycle and build verification](#11-development-cycle-and-build-verification)
- [12. Measurement protocol](#12-measurement-protocol)
- [13. Results](#13-results)
- [14. Comparison charts](#14-comparison-charts)
- [15. Reproduction and data](#15-reproduction-and-data)

VHENG compresses decoded video samples and grayscale sequences losslessly. It accepts video files through FFmpeg or raw frames with a declared layout. Decoding restores tightly packed image samples. Keep the original for audio, subtitles, container metadata and the original compressed stream.

## 1. Release identity and reconstruction contract

**Archive compatibility.** Format 50 alone does not establish compatibility. RC7 checks the stream signature and named pixel format. Keep the matching decoder for older archives and verify restored samples before migrating. Use a fresh destination for each command.

The five-character codes printed by `--formats` identify internal layouts. `--info` reports the signature actually stored in an archive. The binary format byte is 50. Signature selection uses the first **coding plane** after layout mapping.

| Layout | Sample organization | One region | Four regions |
|---|---|---|---|
| QB016 | Addressable 8-bit samples | A108X | A408X |
| QS016 | Opaque active bytes | A108X | A408X |
| QQ016 | 10-bit samples in words | A110X | A410X |
| QD016 | 16-bit grayscale | QD016 | X416Z |
| QW016 | Other addressable integer words | QW016 | X4W16 |

Width and height must both reach 32 samples for four regions. Verify the canonical pixel format as well as the signature. Two layouts can share a signature.

**Reconstruction target.** Compare tightly packed raw input directly with restored bytes. For container or elementary-stream input, compare with the same decoder’s native output for the selected stream, frame order and orientation. Different source decoder versions can produce different native frames.

The archive carries video timestamps and selected presentation fields. Decoding to a raw file emits picture data. Audio, subtitles, original container structure, arbitrary metadata and a display-rotation matrix are outside the reconstruction contract. A raw-file hash tests plane bytes. It cannot test timestamp or color-metadata preservation.

## 2. Building and operating VHENG

Extract the Windows x64 runtime into one directory. Keep avcodec-62.dll, avformat-62.dll, avutil-60.dll and swresample-6.dll beside VHENG.exe. Run the executable without arguments for the interactive menu. The source package uses the MSYS2 UCRT64 C++ toolchain, zlib development files, nlohmann/json headers and the supplied FFmpeg SDK. 

~~~powershell
# In a complete development checkout with the SDK and runtime DLLs
.\Build.ps1 -CompileChecks                 # Build and test the review executable
.\Build.ps1 -CompileChecks -Install        # Also replace the project-root executable
.\VHENG.exe                               # Open the interactive menu
~~~

A plain build goes to build\review. When reporting a test, record which executable you ran. A locally rebuilt executable can have a different binary hash. The archive hash and the decoded-native hash test different properties.

~~~powershell
.\VHENG.exe --formats
.\VHENG.exe --info 'D:\Archives\sample.vheng'
.\VHENG.exe --compress 'D:\Clips\input.mp4' 'D:\Archives\input.vheng'
.\VHENG.exe --compress 'D:\Clips\sample.yuv' 'D:\Archives\sample.vheng' 1920x1080 yuv420p 30000/1001
.\VHENG.exe --decompress 'D:\Archives\sample.vheng' 'D:\Restored\sample.yuv'
Get-FileHash 'D:\Clips\sample.yuv','D:\Restored\sample.yuv' -Algorithm SHA256
~~~

**Folder menu.** Choose 1 for the input folder, 2 to toggle subfolders and 3 for the output folder. Choose 4 to review the file count and start compression, or 5 to exit. Existing destinations and duplicate output names block the batch. The menu retains only the two folders and subfolder choice.

**Reporting.** The active line shows elapsed seconds and the number of finished frames across groups. When the output has been published, the line shows the input name, elapsed time, output bytes, compression ratio and frame count. Each file starts a fresh count. The ratio is the total active image bytes divided by the complete archive bytes. The numerator includes all planes and both bytes of each stored 10-bit or 16-bit word. It excludes source container overhead, audio and row padding. Decompression reports the restored file size and the same ratio. Redirected command output contains a single plain line for each successful file.

**Raw input.** Headerless video needs a width, height, sampling layout and frame rate. Supply the three layout arguments to `--compress` or place a `vheng-yuv.json` filename map in the input folder. The folder menu reads the map beside each raw file, including files in subfolders. Matching is case-insensitive. A missing entry produces a message for that file and the batch continues. Previously saved raw settings are ignored. A wrong but size-compatible layout can pass the frame-size divisibility check.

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

Check the source specification. A file can be divisible by a wrong frame size. Use `--version` for the release label and SHA-256 to identify the exact binary.

## 3. Ingest and upfront dispatch

For container input, FFmpeg opens the demuxer, reads stream information and selects the best video stream. The source feeds packets for that stream to the decoder, drains available frames and flushes at end of input. Decoder thread count is the eligible logical processor count divided by four, clamped to 1–16. This is separate from the codec’s motion helper pool.

For raw input the declared layout supplies the frame size. VHENG requires a positive integral frame count and reads tight native bytes directly. Timestamps start at zero with a duration of one and a time base equal to the reciprocal of the declared rate. Unspecified color properties and an unknown sample aspect ratio match the existing raw video contract.

### Storage and coding planes


![A 4 by 4 luma patch and the samples in each corresponding chroma plane](figures/sampling.svg)


The reader and writer derive a common layout from the FFmpeg format descriptor. The implementation uses av_image_fill_linesizes and av_image_fill_plane_sizes for active rows. Width and height are in 1–65,535. Each physical plane is limited to 512 MiB. Each decoded source plane must supply the required data and signed stride. The PAL8 palette occupies a separate 1,024-byte record. Alignment bytes beyond active rows are excluded.

For example, 4:2:0 uses ceil(width/2) × ceil(height/2) chroma dimensions. In 4:2:2 the chroma planes have full height. In 4:4:4 the planes have full width and height. NV12 and P010 put two channels in one chroma plane. Odd-width packed 4:2:2 retains the complete last storage unit.

When a physical plane needs unpacking, the encoder derives its channel permutation once from the validated offsets, steps, word width and endianness. It extracts all components in one traversal of each row. Complete AVX2 blocks consume 32 bytes for single and two-channel rows, 96 for three equal channels and 64 for four channels or a packed 4:2:2 pair layout. The portable C++ loop handles incomplete blocks and CPUs without AVX2. Both paths rotate alignment bits into the high positions to preserve each original word. Direct input and opaque storage rows keep their original byte order.

1. Visit physical planes in ascending order. Within each, visit components in descriptor order. A regular component must have uniform depth and alignment, an integral sample step, and a valid offset. All steps divide the repeating unit. Every active storage byte must be accounted for once. One otherwise unassigned slot can be carried as an additional plane for formats such as RGB0. A Bayer mosaic is one plane.
2. A channel has active row bytes divided by its component step positions per row. For a straight layout the source rows can be copied directly. Otherwise separate channels and normalize word byte order. For MSB-aligned samples rotate the entire 16-bit word right by the descriptor shift. This preserves the unused low bits. For example, P010 rotates right six before the QQ016 group test.
3. Unseparated formats use QS016. Each physical plane is coded as a byte plane with width equal to its active row byte count. This keeps the exact bit patterns of floating-point values, packed fields, row tails and indexed colors. The palette is one further coding row. The encoder never converts a float to an integer value.
4. Restore the group’s original storage bits before reversing the channel mapping, alignment rotation and byte order. Physical rows are written in their original order. The output scratch buffer is reused for one physical plane at a time. The archive stores the canonical pixel format once, with no per-frame permutation table.

In sections 4–8, the video terms luma and chroma refer to the first and subsequent coding planes. This is a prediction role. The program applies no RGB-to-YUV transform. Each plane has independent coding history. The file header keeps the source image dimensions even if the first coding plane has a different width.

## 4. Pipeline and ownership

![Encoding and decoding pipeline](figures/pipeline.svg)

Each group starts with a spatially coded frame and holds at most 48 frames. Its prediction references and probability counts remain local to the group. A video frame can use spatial prediction, the preceding frame at the same position or a displaced version of that frame. The encoder selects the mode and writes the decisions the reader needs.

When both primary dimensions are at least 32 samples, the primary plane has four independent regions. Each starts with its own spatial boundary and carries its own probability counts to the next frame. The regions can all read the same completed reference. Secondary planes are separate tasks.

![Regional task ownership for a two-worker group](figures/regions.svg)

For 16-bit grayscale, a group can instead use a sorted table of up to 4,096 actual values. The decoder reconstructs the rank of each sample, then replaces each rank with its original value. Constant groups store one level. No intensity rounding or display transform is involved.

The layout determines whether each frame owns byte planes or aligned 16-bit planes. Direct raw input fills these arrays. The source decoder copies or separates its active rows into the same representation. Workers take ownership of the plane they process. Native scan selection reads the words directly. An accepted palette replaces those words with ranks in place. Native ten-bit coding combines blocks of up to 32 aligned words with bitwise OR to detect upper bits. If the result exceeds 1,023, the encoder separates the upper six bits of each word in the block, preserving its low ten bits for prediction. A shifted group converts one plane at a time. On output, inverse alignment, channel interleaving and restoration of storage bits or palette levels share a physical-plane buffer.


| Stage | Work | Owner or result |
|---|---|---|
| Extract | Decode the input stream, copy active rows and capture timestamps and metadata. | Frame owns its native plane buffers. |
| Admit | Collect up to 48 frames in file order. | Each runnable group owns its references, adaptive models and output packets. |
| Classify | Check grayscale palette eligibility or classify ten-bit storage where applicable. | The group determines how subsequent frame prefixes and packet roles are interpreted. |
| Predict | Select a reference and tile map where the layout supports motion. A palette group selects one rank predictor after its spatial opening frame. | Selected instructions and any required warped reference. |
| Emit values | Walk native planes in causal raster order. Emit zero decisions and nonzero error symbols. | One zero/error packet pair per region or secondary plane per frame. |
| Publish | Measure completed packet lengths, write the group envelope, then write the packet spans in prescribed order. | Group extent can be indexed by the reader without decoding its pixels. |

References, probability counts and raster history have different lifetimes. References and probabilities carry within one group. Row histories restart for each region or secondary plane image. Arithmetic intervals restart at each packet. Frames 0–47 therefore share learning, while frame 48 can start independently. Worker completion order has no effect on the order of published groups.

### State lifetimes

| State | Reset or release boundary |
|---|---|
| Process layout and codec dispatch | Fixed after the input layout or archive header is validated. |
| Previous native planes | Replaced after the current frame finishes. No reference crosses a group boundary. |
| Probability counts | Updated in symbol order within a group. A new group starts from defined priors. |
| Error neighbours and raster scratch | Logical history resets at each region or secondary plane image. Dimensioned storage can be reused. |
| Probability interval | Independent per packet. Termination belongs to that packet. |
| Group output | Retained until earlier groups have been published. |

### Regional geometry

For a split primary plane compute x = 16 × floor((width + 16) / 32) and y = 16 × floor((height + 16) / 32). This places both cuts on 16-sample boundaries. Region order is top left, top right, bottom left, bottom right. Right and bottom extents absorb partial tiles. For a 1920 × 1080 plane the four rectangles have widths of 960, with heights 544 and 536. A smaller unsplit plane has one full-size rectangle. The stream stores no cut coordinates.

Spatial neighbourhoods use region-local coordinates. Reset the running error history at the start of a row and column histories at the start of each region image. Preserve probability models between frames within each group. Motion positions and the first-plane tile map use absolute plane coordinates.

## 5. Video motion search and tile selection

| Mode | Reference used to sample pixels | Encoder search |
|---|---|---|
| 0 | Spatial luma throughout | None |
| 5 | Preceding frame at the same position | None |
| 6 | Preceding frame with a quarter-pixel displacement per selected tile | Interpolated grid seed, then full tile scoring |

The first frame of every group is spatial in every plane. Each subsequent frame can reference only the immediately preceding reconstruction in the same group. The encoder keeps one previous plane per component. Mode 5 borrows that plane directly. Mode 6 owns the interpolated samples. A new frame replaces the retained plane after its consumers finish. Group state is discarded at the boundary.

For video layouts the writer starts with spatial luma, scores the same-position alternative and then scores the directly searched alternative. Equal scores keep the earlier candidate. Secondary planes make independent choices. A frame with fully spatial luma can still use its preceding color planes.

**Searching a node.** Nodes lie on a 32-pixel grid. For each, the encoder tries integer displacement components from −8 to +8 in nested y/x order. Interior nodes sample 8×8 positions, four pixels apart, around the node. Boundary nodes clip the sampling window, and reference coordinates saturate to the image edge. The score is 32 times sampled absolute difference plus the Manhattan length of the displacement. Strict improvement replaces the winner. An incomplete row sum that already makes winning impossible ends evaluation of that candidate. These node scores locate vectors. They differ from the tile scores used to choose a frame reference.

**Integer search implementation.** The encoder selects the interior routine before scanning a band of grid rows. For a sampling window starting at (x, y), direct reads require x ≥ 12, y ≥ 10, x + 32 + 12 ≤ width and y + 28 + 10 < height. This covers the complete 32-sample load on the final sampled row at the largest permitted displacement. The portable path reads every fourth position. AVX2 masks the same positions, using byte absolute differences or zero-extended words with signed 32-bit differences. Both reduce the row before checking the cutoff. All other windows use the clipped scalar loop. The three routines share candidate order, displacement penalty, extension and tie handling.

A winning node at the search boundary may extend one ring at a time. Each step checks the next reachable edge in the direction of the winning component, then its corner when both axes qualify, then offsets −1, +1 through −4, +4 along the edge. The search stops when the winner falls inside the current ring. X reaches ±12 and Y reaches ±10. At |X| above 10, |Y| is at most 8. The integer node search is a preliminary estimate. Final tile scoring uses all valid positions.

**Reference for selection.** The encoder interpolates the displacement of the four surrounding grid nodes with integer weights totaling 1,024. For weighted sum S, the preliminary reference position in thirty-seconds of a pixel is 32 times the native coordinate plus floor((S+16)/32), clamped to the valid extent. Bilinear sample interpolation adds 512 before dividing by 1,024. This plane supplies the reference and map comparisons below.

**Motion cost estimate.** The encoder prices the integer grid with the calibrated nine-bit node labels in Motion.hpp. It charges one byte plus the shorter of the packed and level-1 zlib lengths. The length estimate influences reference selection. Only the final selected tile vectors enter the file. The reader does not need the grid or a zlib field decoder.

The luma tile map covers 16 × 16 native pixels per tile, with partial tiles at the right and bottom edges. A set bit selects motion compensation. A clear bit selects spatial prediction.

1. Compute the spatial reference cost per tile using a table indexed by absolute error a with 256, 1,024 or 65,536 entries for byte, native ten-bit or wide video samples. Its entry is round(256×log2(1+2a)).
2. For each temporal alternative, start with the spatial score and subtract temporal error costs. The running gain only decreases. A gain below 16×pixel_count cannot qualify for either the close list or the coarse temporal map. Check that condition at row boundaries. Equality continues.
3. Mark temporal when the final gain exceeds 32×pixel_count. Record close contenders for inclusive gains from 16×pixel_count through 64×pixel_count. In units of the coarse estimate, the selection threshold is one eighth bit per pixel. Only coarse temporal winners add gain to the reference score.
4. Charge 2,048 coarse units per estimated byte. Mode 5 pays the map and its four-byte length. Mode 6 also pays the grid estimate and a four-byte length. Keep two reference finalists. The spatial-only starting candidate has zero gain.
5. If the finalists are within width×height coarse units, compare detailed costs on tiles where the predicted pixels differ. Both alternatives see the same incoming unrestricted luma model. Charge their packet-length difference, retain the earlier winner on a tie, and use the result to select the reference.
6. Reprice the winner’s close tiles using the existing detailed model and the change in run cost. Flip only on strict gain. Remeasure any changed map. For mode 6, refine the displacements of the selected tiles before writing the luma packets.

**Coarse cost implementation.** The encoder loads 16 interior samples per row in one AVX-512 operation or two groups of eight for AVX2, widening to signed 32-bit lanes for prediction. The portable implementation uses the same fixed-width row. All implementations preserve the table indices, per-row cutoff and tie behaviour above. The top and left tile bands and incomplete widths keep the scalar edge rules. The selected instruction set has no stream field.

**Direct3D 11.** An eligible multi-frame video session attempts to create a hardware scoring lane. Two typed sample buffers alternate as current and previous. The first submission supplies the reference. A 16 × 16 shader group calculates spatial and stationary scores per tile, with the video early rejection limit. CPU grid search overlaps submission. The readback contains pairs of scores. The CPU still chooses motion, refines tiles, prices maps and writes packets. An unavailable lane falls back to CPU scoring. The dedicated grayscale path uses CPU selection. The decoder has no GPU scoring dependency. The recorded user runs did not log device utilization.

**Map vocabulary.** Tag 0 sends one literal bit per tile. Tags 1–7 encode alternating row runs with Rice parameter k=tag−1. Each row starts with its first bit value. Length minus one has a bound derived from the remaining columns. At maximum quotient the stop bit is inferred, and the remaining range determines the suffix width. The encoder prices all seven parameters. Literal wins an equal-length tie, and among winning run forms the first strictly shortest one survives. Padding must be zero.

Detailed tile and reference pricing uses pooled first-plane probabilities. The encoder keeps these estimates separate from the probability subdivisions used for final coding. In particular, the tile estimate uses native zero gradients and horizontal and vertical activity. Final coding uses compensated gradients in temporal interiors, the four immediate flag combinations and the video activity bands described in section 8. Both pricing and emission use the compensated sign key on temporal interiors. They train distinct sign counts. The decoder follows the transmitted instructions without repeating the reference search or tile pricing.

**Secondary planes.** Each eligible plane beyond the first uses its own dimensions and 16 × 16 tile coordinates. Compute spatial and same-position scores as in steps 1–3. Keep the map only if the gain strictly exceeds 2,048 times its byte length including the four-byte prefix. The encoder omits the close-tile list and detailed repricing on these planes. An absent map selects spatial prediction everywhere on that plane. Both sides use the compensated gradient key on temporal interiors. No chroma vector grid is transmitted.

### Selection and reconstruction

The encoder’s preliminary grid, scores and alternative maps are temporary. Once a map is final, a decoder needs only its selected reference mode, final displacement corrections and the causal samples used in prediction. The integer grid price can therefore affect the winning mode without appearing as a field in the file.

### Final motion and field syntax

The selected mode 6 map is fixed for refinement. Use one vector per set bit in raster order. For a tile of valid size a by b starting at x,y, take the grid seed at x + floor(a/2), y + floor(b/2). Convert each bilinear grid sum S into quarter pixels by floor((S+128)/256). Replicate the last grid node at its outer edge.

**Shared quarter-pixel interpolation.** Scoring and final reference construction use the same bilinear interpolation on the encoder and decoder. A complete 16×16 destination tile can use the interior routine when its 17×17 source footprint is in bounds. Other tiles replicate edge samples by clamping each tap. AVX2 processes eight positions at a time and AVX-512 processes sixteen. The horizontal sum for the second row is retained as the first sum of the next row. Intermediate sums remain unrounded. The final value is the weighted sum plus 8 divided by 16 with integer truncation. Portable C++ uses the equivalent four coefficients. Scoring compares the running cost after each completed row. Zero offsets retain the preceding frame samples.

Score that seed, then visit the eight surrounding positions at steps 4, 2 and 1 quarter units. Each step uses the center at its start and visits offsets in increasing y, then increasing x. Strictly smaller sums of absolute sample differences win. All 256 sample positions count on a full tile. A partial tile uses every valid position. Stop a losing candidate at a row boundary when it can only tie or lose. An exact match needs no more search.

Both endpoints clamp 4x + dx and 4y + dy to the picture in quarter units. Divide each by four to obtain the top-left sample and remainders u and v. The four integer weights are (4−u)(4−v), u(4−v), (4−u)v and uv. Replicate the image edge, add 8 to the weighted sum and divide by 16 with integer truncation. Clear map positions retain the preceding frame’s unshifted samples for neighbouring reference reads.

When the entire retained field is zero, both paths borrow the preceding samples directly. A mixed field starts with the preceding plane and overwrites tiles with nonzero displacement. The vector packet precedes the map. Read its bounded length and payload, read the map, then decode one signed X correction followed by one signed Y correction for each set tile. Predict each axis from previously restored selected neighbours. Take left, above and above-right when available, substituting above-left for a missing above-right. With zero, one, two or three available neighbours, use zero, the single component, the mean truncated toward zero or the median respectively.

Each field starts a new byte range packet and two independent banks of equal-odds probabilities. For correction d, set m = |d| + 1 and k = floor(log2(m)). Send k one bits followed by zero, with a separate probability for each position. Send the k lower bits of m from high to low with probabilities indexed by bit position. Send a sign bit only for nonzero d, with one meaning negative. Restore the predicted value plus d before narrowing. Video X and Y are bounded by ±55 and ±47 quarter units. Native scan axes are bounded by ±1. Reject out-of-range displacements and require exact range termination. Each retained tile entry occupies two bytes in memory. The vector packet limit is five bytes plus 56 per video tile or 16 per native scan tile, derived from the maximum number of binary decisions and two byte shifts per decision.

### Video frame commands

For video layouts QB016, QQ016, QW016 and QS016 each frame starts with one command byte. At group entry it must be exactly 128. On later frames bit 7 is clear. Bits 0–2 select luma mode 0, 5 or 6. Values 1–4 and 7 are invalid. Bit 3 indicates a map for plane 1, bit 4 for plane 2 and bit 5 for plane 3 if present. A bit naming an absent plane is invalid. Bit 6 is reserved and must be zero.

After the command and frame metadata, read the vector field for mode 6 only. Read a first-plane map in modes 5 and 6. Then read each indicated secondary map in ascending plane order. Each field and map has a four-byte little-endian length. Value packets follow in task order (section 9). For example, a three-plane frame with command 29 uses luma mode 5, no field, and three maps. Command 30 adds a luma field before those maps. Neither command changes the stored dimensions or sample precision.

## 6. Native-word prediction and storage

**Wide video.** QW016 uses the full 0–65,535 storage range with 16 magnitude orders, the standard video search and maps, and the base zero probabilities. The first threshold has separate spatial and temporal histories. The helper represents each of nine sign contexts with 17 possible neighbouring error widths, including width 16. The scan-specific palette selection applies only to QD016.

**Shared video policy.** QQ016 uses the same luma motion syntax as QB016 with ten magnitude orders, 16-bit storage and an upper prediction bound of 1,023. Each chroma plane may independently use a previous-frame map. Orders 8 and 9 start at equal odds and have no fitted tie adjustment. Prediction differences, corrected sums, interpolation and scoring remain wide.

**Precision at group entry.** For all QQ016 formats, test all normalized words across all planes for membership in the set 0, 4, 8, …, 1,020. Stop on the first word with any bit from mask 0xFC03 set. If all qualify, signal storage mode 2 and use the byte video routine on words divided by four. Every prediction and history uses those byte values. The decoder multiplies by four only for native output. No rounding occurs. Any set low bit or upper storage bit disqualifies the entire group. If the group fails this test, use the ten-bit routine with base mode 0 for clean storage or base mode 1 when upper bits must be recorded. Adding the gradient flag produces byte 4 or 5 respectively.

**Group gradient scale.** For a native ten-bit group, encode the opening primary regions at the ordinary and four-level gradient scales. Compare the combined zero and nonzero packet lengths. A strict saving selects the four-level scale and retains its probability history. Otherwise retain the ordinary result. Bit 2 of the storage byte signals the winning scale. The bit affects only the luma gradient and activity classes. All sample values and errors retain their full precision. Shifted-byte groups skip this comparison.

**Native depth.** The opening command is 128 for native words, 192 for spatial ranks or 193 for same-position ranks. Later native frames carry command 0 for spatial or 2 for quarter-pixel prediction on selected tiles. Command 2 carries a length-prefixed vector packet and then a length-prefixed tile map after the metadata. Palette continuations follow the opening command and omit the command byte.

On temporal tiles add the median of causal reference differences to the selected reference and clamp to the native sample range. Each region or secondary plane carries a zero packet followed by an error packet. A ten-bit group with nonzero upper bits has one additional packet per plane, either empty or one byte per sample in raster order. Each byte is in 0–63. Restore these upper bits after reconstructing the ten-bit values.

For a ten-bit example, storage word 0x8401 contains native prediction value 1 and upper-six-bit value 33. A plane with nonzero upper bits stores that upper value along with those for its other samples. Restoration computes `sample | (upper << 10)`. A completely clean group omits the padding role for every plane and frame.

**Native 16-bit selection.** The encoder compares the spatial median with the corrected same-position value of the preceding slice. In each 16 × 16 tile an exact hit costs zero and a miss costs one plus twice the bit width of its absolute error. Ties stay spatial. Use command 2 only when the estimated positive gains exceed eight times the combined byte lengths of the zero-grid estimate, map and both four-byte lengths. The zero-grid estimate is computed once per native group of two or more frames.

**Local scan search.** Start each selected tile at zero displacement. Score zero and its eight immediate quarter-pixel neighbours using the full tile rule in section 5. Skip the integer grid search and the one- and half-pixel steps. Keep the same vector predictor and packet representation with one-quarter-pixel limits. Palette groups omit the field and map. Only command 193 retains a preceding rank plane.

### Ten-bit storage byte

| Byte | Value path | Upper-bit role | Luma gradient scale |
|---:|---|---|---|
| 0 | Native | Omitted | Ordinary |
| 1 | Native | Present | Ordinary |
| 2 | Exact shift by two | Omitted | Byte |
| 4 | Native | Omitted | Four levels |
| 5 | Native | Present | Four levels |

The width of the storage word does not change the number of spatial positions. One ten-bit luma word contributes one prediction and one reconstructed word. The shifted mode requires the entire group to qualify, including all chroma words.

## 7. Reversible grayscale palettes

Each QD016 group starts with an independent reference and probability history. The opening command selects a representation for the group. The decoder reads this command directly and does not repeat the encoder’s estimate.

| Opening command | First frame | Remaining frames |
|---|---|---|
| 128 | Native words, spatial | Explicit command 0 or 2 per frame, as in section 6 |
| 192 | Spatial palette ranks | Spatial palette ranks |
| 193 | Spatial palette ranks | Same-position prediction from the preceding reconstructed rank plane |

### Table and prediction

For both palette commands, a four-byte little-endian byte count and a table follow the opening frame metadata. The table contains 1–4,096 strictly increasing 16-bit levels, stored as canonical little-endian base-128 differences starting from zero. Only the first difference may be zero. The decoder rejects empty tables, overflow, invalid differences and any rank outside the table. Command 193 requires at least two frames and two levels. Palette continuations carry no frame command, motion vector or tile map. Frame metadata and each regional packet pair retain the group framing rules.

The rank of a sample is its zero-based position in the sorted table. The highest legal prediction is the last rank. Command 192 and the opener of 193 use the spatial median on ranks. With one level, every rank is zero.

For subsequent frames of command 193, subtract the preceding frame’s corresponding rank from each available left, above and upper-left rank. Predict the correction with the same causal median, using the sole available neighbour on the top and left edges and zero at the origin. Add that correction to the preceding rank at the sample position, then clamp to the legal rank interval. Apply the coded error before table expansion. Interior gradients use the compensated neighbourhood. The zero model keeps the palette activity rule in section 8.

After a complete rank plane has been reconstructed, the decoder may reuse the preceding plane’s storage for expanded output. The current ranks become the next reference. A group never reads the preceding group’s ranks. Native words are written in the byte order of the named grayscale format.

### Encoder selection

Discovery stops at the 4,097th distinct word and selects native coding. A single level selects a spatial palette. For 2–4,096 levels, the encoder evaluates the same set of up to eight 16×16 tiles per frame for all three choices. The deterministic sample takes one tile from each equal-count stratum of the raster tile list, clips partial edge tiles and weights each cost by the number of tiles in its stratum.

The estimate charges twice the bit width of the absolute error, with zero cost for an exact prediction. Native coding takes the cheaper of the spatial and same-position estimates per tile. Each palette alternative uses one prediction rule for the entire group after the spatial opener. Tied palette costs favor spatial prediction. The table charge includes the entire delta-coded payload and its four-byte length.

If same-position ranks win against spatial ranks, two safeguards apply. On changed interior samples, compare the sign of the native change with the signs of the preceding frame’s centered horizontal and vertical differences. Accumulate signed agreements per axis per tile. Add the larger absolute axis sum from each tile. If three times this total exceeds the number of changed samples with a nonzero slope, or eight times the table charge exceeds the same-position residual estimate, reject the same-position choice. In that case use spatial ranks only if their estimate including the table strictly beats native coding.

Otherwise choose the cheaper palette method when its estimate plus the table is below the native estimate. For estimates at most 1% above or equal to native, the palette can still win if at least 16 sampled non-opening tiles express a preference and at most one in 32 of those votes disagrees with the selected palette predictor. The remaining groups use native coding. The estimate requires no competing complete encodes.

### Index example

For sorted levels [0, 1000, 1002, 4095], the transmitted deltas are [0, 1000, 2, 3093]. An input row [1002, 1000, 1002] becomes [2, 1, 2] with upper bound three. Summing the deltas and indexing that table recovers each original word. In the extreme case of one level, the table determines every sample. A group with 457 levels uses the interval 0–456 even though the admission ceiling is 4,096.

## 8. Raster prediction, zero decisions and nonzero errors

The encoder can queue nonzero errors for a helper while the calling thread emits zero decisions. Both preserve raster order in each region. Only the encoder needs separate price histories for future tile choices. The last frame in a group has no subsequent tile selection. Its value coding still updates the transmitted model normally.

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

### Selecting the zero probability

For 8-bit and 10-bit primary coding, define B = column parity when F = 0, otherwise F + 1. The zero row is (5 × zero key + B) × 5 + D4. This gives 5,175 base rows with three probability slots each. It removes the horizontal and vertical activity classification from the actual primary zero decision. The encoder's separate tile estimate can still use activity.

For 16-bit primary coding, activity is twice horizontal plus vertical, except when F = 0, where it is twice vertical plus column parity. For palette groups substitute twice the indicator for predicted rank zero plus the indicator that both preceding ranks exist and are equal. The index is ((zero key + 207 × activity) × 4 + F) × 5 + D4. Use a single probability there.

On secondary planes let position = 4 × abs(K) + 2 × row parity + column parity. For 8-bit and 10-bit data the compact row is 9 × position + 2 × F + band, and slot D2 selects the probability. Only F = 0 can have a zero population, so the other three flag pairs need two rows each. Wide secondary data uses (4 × position + F) × 3 + D2.

### Recent misses in video planes

The byte and ten-bit paths retain the hit or miss outcomes for up to eight preceding samples on the current row and eight earlier samples in the same column. One byte per column and one running byte for the current row suffice. Read the column before shifting in the next outcome. Reset the running byte at the left edge and the histories at each new region or secondary plane image.

Let A be the number of misses across those two histories. On the first plane, calculate S = A − D4 − 2(Lm + Tm). This discounts positions the base context already distinguishes. Use the following bands within each base context.

| Plane | Band 0 | Band 1 | Band 2 |
|---|---|---|---|
| First | S ≤ 0 | S = 1–5 | S ≥ 6 |
| Other | A = 0 | A = 1–3 | A ≥ 4 |

For example, A = 10 with one immediate miss and two D4 misses gives S = 6. The next decision uses the third probability at the same base index. The decoder derives the band before it reads the current bit. QD016 and QW016 use the base zero model directly.

### Coding a known miss

For prediction P and inclusive ceiling U, the negative and positive room are P and U−P. Let M be the larger room. The legal absolute error m lies between 1 and M. Start at order e = 0 and ask whether m reaches T = 2^(e+1) while T ≤ M. A yes advances e. A no ends the threshold sequence. No bit is emitted when the bound already rules out the next threshold.

| Decision | Context within the absolute gradient key |
|---|---|
| First plane, T = 2 | Spatial or temporal mode and the larger left/above error class. Byte and ten-bit video paths further distinguish A ≥ 8. |
| First plane, T = 4 | Larger left/above error class. |
| First plane, T ≥ 8, and every threshold on other planes | One of three classes for the larger absolute neighbour error N, namely N < T, T ≤ N < 2T, or N ≥ 2T. |

The early classes are 0, 1, 2–3 and ≥4. Each column stores the bit width of the absolute prediction error. This makes both the early classes and the later threshold comparisons available from the same row. The video writer maintains separate coding slots while continuing to update pooled probabilities for detailed tile pricing. Depth selection uses its own deterministic tile score.

After the last threshold, start at 2^e. Visit suffix weights from 2^(e−1) down to one. Skip a weight if adding it to the current partial value would exceed M. Otherwise read one bit from the absolute-key and suffix-position bank. A set bit adds the weight. For example, if M = 5 and the magnitude has reached four, the weight two is impossible. Only the last bit separates four from five.

### Error direction and sign

Infer the sign when the magnitude fits on only one side of P. Otherwise use a sign context with the current absolute key and order. Write l and t for the signs of the reconstructed left and above errors, each in {−1, 0, +1}. Define direction as −1 for negative K and +1 otherwise. The sign slot is 4 + direction × (l + 3t). These nine slots distinguish the two neighbours independently and share mirrored gradient situations.

The label is one when the actual error is negative, inverted if the expected direction is negative. On the first plane, two matching nonzero neighbour signs establish that direction. In every other case use the gradient direction. A spatial first-plane interior with L = T, D different from L and P = L uses the fitted odds from TieOdds.hpp for orders below eight. The index is 2 × (8 × abs(K) + e) plus the indicator for matching nonzero signs. With odds W, underlying counts z and o give the temporary zero count round(1023 × 65536z / (65536z + Wo)), clamped to 1–1022. The other count completes the total of 1,023. Only the underlying pair keeps the observed label for subsequent samples.

### Reconstruction order

The primary byte and ten-bit reader obtains both diagonal terms in one gradient lookup. It can resolve the zero decision before evaluating the median. Palette activity depends on the predicted rank, so this ordering does not apply there. On a miss the reader takes one bank reference for the magnitude and sign. It tests the first two thresholds directly and calls the separate primary tail for orders two and higher. Secondary decoding keeps this tail inline. Suffix probabilities use absolute bit positions. When only one sign fits, the reader consumes no sign decision. It commits the updated hit history, sign and error width to the column before proceeding.

### Starting probabilities and updates

Each region and secondary plane begins a group with independent integer count pairs. Priors.hpp supplies packed high-nibble zero counts and low-nibble one counts. The zero banks come first, then exponent, suffix and sign priors for orders 0–7 per key, then the first-plane early-magnitude priors. Higher orders begin at 1 and 1. The two matching-sign slots 0 and 8 on the first plane start from the shared-sign priors. All three later magnitude bands begin from the same exponent prior for their key and order. Busy and quiet first-decision histories have identical starts. Zero bands inherit the same base prior.

For F = 0, pool the original horizontal cases at the same vertical activity and round their combined zero share to a strength of 16, clamped to 1–15 zeros. For multiregion video the immutable starting rows receive the overrides in `ZeroStart.inc`. For the compact primary model, pool the activities matching the selected parity when F = 0, or all four activities otherwise. For each slot take the rounded mean total and multiply by the aggregate zero share, then round and clamp to keep both counts positive. See `ValueContext.hpp` for the integer definitions.

For each coded decision increment the selected count. At a total of 1,024, replace each count c by floor((c+1)/2). First-plane hit decisions and the first two magnitude thresholds on any plane shorten at 256 using the same rounding. Suffix and sign counts use the ordinary limit. Probability histories persist across frames within the group. Range state restarts with each packet.

Each probability occupies four bytes. The low 16 bits hold the zero count Z and the high 16 bits hold the total N on little-endian x64. Primary decoding updates these fields separately. Secondary decoding adds 0x10001 for zero or 0x10000 for one and performs rescaling separately when needed. The count bounds prevent a carry between fields. Both implement the same update. No transition table is transmitted.

### Byte range coding and termination

The decoder selects its interval with an unsigned mask. If normalization is required it consumes one or two bytes with a bounds check. A probability no smaller than 1/1,024 and the normalized width guarantee that two bytes suffice.

Use a 32-bit width initially 4,294,967,295 and a 64-bit low accumulator initially zero. Before a decision the width is at least 2^24. The exact split is floor(width × Z / N). Both directions compute this quotient with an upward-rounded 64-bit reciprocal and a double-width product. Both outcomes have positive width. The implementation is in VHENG_Entropy.hpp and IntervalSplit.hpp.

| Operation | Zero | One |
|---|---|---|
| Encoder | Set width to split | Add split to low and subtract split from width |
| Decoder | If code < split, set width to split | Otherwise subtract split from code and width |

While width is below 2^24, shift it left by eight. For each shift the encoder advances its carry cache once. The decoder shifts its code left by eight, discards the old high byte and inserts the next packet byte. The decoder starts by requiring an initial zero byte, then loads four bytes in most-significant-first order as its initial code. It rejects an initial code outside the interval.

The encoder starts with cached byte zero and no deferred bytes. On an advance, take the low 32 bits B and the carry above them. If B is below 0xFF000000 or a carry is present, emit the cached byte plus carry and resolve deferred bytes to 0x00 with carry or 0xFF without it. Cache the high byte of B. Otherwise defer one more byte. Retain the low 32 bits of B shifted left eight.

At end of packet advance five more times to resolve the low endpoint. An empty decision sequence produces five zero bytes. A complete decoder must consume the entire packet and finish with code zero. It rejects early exhaustion, extra bytes and an unresolved endpoint. Group lengths and these consistency checks do not authenticate an archive. Verify a native hash when integrity matters.

## 9. Archive grammar and group indexing

| File header field, in order | Bytes | Interpretation |
|---|---:|---|
| Signature and version | 5 + 1 | ASCII stream revision and binary version 50. |
| Width, height | 4 + 4 | Picture dimensions. |
| Pixel format | 1 + N | Length N followed by N bytes of the canonical FFmpeg format name. |
| Source time base | 4 + 4 | Numerator followed by denominator. |
| Frame count | 8 | Determines group count and population of the final group. |

Each group begins with an unsigned little-endian eight-byte count of the bytes following that count through the end of this group. The number of groups is ceiling(frame count / 48). Only the final group can be short. No end marker follows the final group.

### Packet roles and lengths

A QQ016 group body begins with its storage byte (section 6). The other layouts begin directly with width selectors. Define P as the number of coding planes, R as 1 or 4 primary regions, and T = R + P − 1 tasks. First visit primary regions in raster order, then secondary planes in ascending order. Each task contributes a zero packet followed by a nonzero packet. For groups with upper-bit storage, the last task of each plane contributes one additional padding role immediately after its pair.

There are 2T roles without padding or 2T + P with padding. The maximum is 18. Pack four two-bit selectors per byte, least-significant first. The selector plus one specifies a one-to-four-byte little-endian length field for that role. Unused selector bits are zero. All frames in a group share these widths. The final role of the final frame consumes the group remainder without a length prefix. Map, vector and palette payloads use separate four-byte lengths.

For ordinary split planar YUV, P = 3 and R = 4. Six tasks give twelve roles in three selector bytes. If a native ten-bit group needs upper bits, there are fifteen roles and four selector bytes. The primary padding follows the bottom-right error packet. For split grayscale, four tasks give eight roles in two selector bytes.

One metadata selector byte immediately follows the opening command of each group. Mode 0 supplies a literal 48-byte record for every frame, including frames with an inferred command. Mode 1 supplies the opening record alone. Later frames inherit duration and all eight metadata words and add duration to the previous signed timestamp. Overflow is invalid. The encoder checks all fields across the complete group before selecting mode 1.

The 48-byte metadata record contains signed 64-bit timestamp and duration, followed by eight 32-bit fields covering color range, color primaries, transfer characteristic, matrix, chroma location, sample-aspect numerator and denominator, and interlace flags. In a palette continuation, there is no intervening command byte, so a literal metadata record begins immediately at the frame boundary.

### Indexing example

The first group length starts at byte 31 + N, where N is the pixel format name length. If its value is B, the body starts eight bytes later and the next length is at 39 + N + B. The reader checks every span against the remaining input, derives the final population from the total frame count and rejects trailing bytes. Seeking to a group needs no earlier history. Decoding a later frame inside that group requires its predecessors.

## 10. Parallel reconstruction, throughput and memory

The reader assigns L = min(group count, eligible physical cores) group lanes. With H available logical processors, a lane uses min(task count, floor(H / L)) participants including its coordinator. The helper team persists for the group. Participant p processes tasks p, p + team size and so on. With eight active lanes and sixteen logical processors the two participants in each lane retain their respective columns. Fewer groups can expose more participants per group. This policy also applies to single-plane grayscale.

A lane reads packet lengths and prepares its destinations before workers borrow them. The motion reader restores each selected vector, validates its bounds and immediately interpolates the displaced tile using the immutable reference. It retains the neighbouring vector history required by later tiles. The workers complete the frame before the reader publishes the next reference. Independent regions do not permit arbitrary jumps across frames.

The encoder allocates group coordinators against physical capacity and shares a logical-worker budget for nested work. Unavailable secondary jobs can run inline. The coordinator offers deferred secondary work again after submitting the first primary error batch. The two-buffer error helper consumes ordered batches across primary regions. The last batch for a region completes its own stream pair. No CPU count is stored in the archive.

**Output.** Each decoder lane writes to the offset determined by its first frame and the active bytes per frame. On supporting Windows volumes, parallel output uses temporary sparse allocation. For outputs of at least 128 MiB, a shared byte counter requests coordinated flushing at 128 MiB intervals. A large frame triggers at most one request per completion. The reader clears and verifies sparse status before publishing. When sparse allocation is unavailable the writer uses regular allocation. Output size and storage throughput remain important for large raw files.

For even-sized 8-bit 4:2:0 a frame uses 1.5 × width × height bytes. At 7680 × 4320 that is 49,766,400 bytes per frame. Current, reference and warped buffers, packets and group concurrency all affect peak memory. On 16-bit grayscale, the spatial palette reader can expand indices in place. Stationary palettes retain the current rank plane and reuse the prior plane for output. AVX2 validates blocks of ranks before expansion.

The command-line application refuses an existing output. It writes a temporary file beside the intended destination and publishes a completed result. Leave enough storage for the output, including a complete raw sequence on restore. On error, inspect the return code and diagnostic before retrying with an unused destination.

## 11. Development cycle and build verification

The project used AI-assisted implementation and analysis. Human decisions set the reconstruction target, acceptable processing cost, test inputs and adoption criteria. A change to prediction affects the error sequence. A change to entropy coding can reduce the cost of the same errors. The development process examined those mechanisms separately and used whole archives to measure their combined effect.

Format 50 uses causal spatial prediction and optional previous-frame tiles. Earlier experiments with general rectangle discovery, long-range reference searches and adaptive cuts are outside this encoder. The adopted design keeps independent groups of 48, a final partial group, previous-frame references within each group and a reversible table option for grayscale data.

Changes to storage mapping or instruction syntax require a matching reader and a verified native round trip. Performance-only changes also use byte comparisons to detect a changed choice or coding history. SIMD development compared interior tiles and boundary cases with the portable implementation. Regression tests include malformed input and the 49-frame demonstration. Timing runs use the installed application.

The reader verifies group bounds and packet consumption. An archive can still change into another legal archive. Retain a trusted digest of the native sequence if long-term verification is required. The application stores active image samples. Medical reconstruction in these tests does not validate clinical metadata, anonymization or diagnostic suitability.

### Implementation map

| Location | Responsibility |
|---|---|
| VHENG_UI.cpp | Commands, folder settings, status and cancellation |
| VHENG_Spatial.cpp | Group preparation, video selection and ordered emission |
| reader/VHENG_Spatial.cpp | Header validation, index, group dispatch and output |
| detail/spatial/Layout.hpp and PackedSamples.hpp | Sample mapping, regions, packet order, storage reversal |
| Prediction.hpp, Raster.hpp and ValueContext.hpp | Common neighbourhood, history and probability definitions |
| Motion.hpp, QuarterMotion.hpp, TilePrice.hpp and TileMap.hpp | Motion, refinement and signaling |
| GpuScore.hpp and TileShader.hlsl | Optional Direct3D 11 scoring |
| WorkerBudget.hpp, MotionRows.hpp and ErrorHelper.hpp | Encoder work allocation |
| NativeGroup.inc and reader/detail/spatial/NativeGroup.inc | Grayscale selection, expansion and reconstruction |
| reader/detail/spatial/DecodeTeam.hpp and Values.hpp | Persistent regional tasks and value decoding |
| VHENG_Entropy.hpp and IntervalSplit.hpp | Integer probability updates and range intervals |

Unqualified feature headers are under `detail/spatial`. The release build compiles the encoder, reader and user interface as separate translation units. The standard Build.ps1 invocation uses C++20, optimization level 3, NDEBUG and VHENG_SENSORS=0. The development option `-Sensors` enables instrumentation. Runtime validation, cancellation and output publication remain required in both modes. A locally compiled executable can have a different hash.

### SIMD dispatch

GCC's x86 feature check includes operating-system support for the required register state. AVX-512 selection requires AVX2 and AVX-512F, BW and VL. Each kernel has its own available implementations. A processor that supports AVX-512 can still run an AVX2 kernel. The archive has no CPU-specific flag.

| Operation | Selected implementation and limits |
|---|---|
| Packed sample extraction | AVX2 for complete supported blocks. The portable loop covers tails and other CPUs. |
| Ten-bit storage inspection | Block tests and scalar tail check the same masks before model selection. |
| Integer motion search | AVX2 on eligible interior nodes. Border reads remain clipped. |
| Coarse video tile pricing | AVX2 or AVX-512 on regular interior rows. Accumulation and the cutoff stay at row boundaries. |
| Fractional scoring and warp | Shared integer bilinear interpolation. AVX2 handles eight positions and AVX-512 handles sixteen. The scalar path covers edges. |

### Verification procedure

Confirm the candidate hash, then compare original and restored raw bytes. For code changes compare complete archive hashes as well, where the syntax and encoder decisions are meant to be identical. Exercise partial groups, both sides of the 32-sample region threshold and a malformed packet. The [release record](BUILD_RESULT.txt) distinguishes the completed suite from this suggested development procedure.


## 12. Measurement protocol

Use the median elapsed time and median complete archive bytes for each input and codec. Sum these medians over matching inputs before computing ratios. MB and GB are decimal. Timing includes application launch, file I/O and writing raw output. Preparation and SHA-256 verification are outside the timing interval. Shorter times are better.

RC7 and FFV1 Fast-32 each have three new runs. Lossless x264 and JPEG XL each have five stored runs from earlier sessions. The main comparison excludes both 8K recordings. Different layouts of a title count as separate inputs.

**Host.** Windows 11, Intel Core i9-11900K, eight physical cores and sixteen logical processors. The harness ran one codec process at a time. For the 55 regular inputs it rotated the start by 0, 17 and 37 positions, alternating codec order. It processed each 8K recording separately after extracting its raw frames. The new tests used drive C for restored output. No rejected timing outliers were removed.

**FFV1 Fast-32** is this project's label for an FFmpeg 9.1 configuration. The pilot compared 16, 24 and 32 slices with `range_tab` and context 1, plus 16-slice context 0 and Rice alternatives. It selected by decode time among results within 1% of the smallest pilot archive on each of three clips. The selected single-pass profile uses FFV1 level 3, 32 slices, context 1, range_tab, GOP 48, no slice CRC and bitexact Matroska. Encoding uses automatic threading. Decoding uses automatic threading except for 16 threads on 8K. The pilot did not establish a universal fastest setting.

**Stored references.** The H.264 comparison uses lossless libx264, medium preset, QP 0, GOP 48 and scene-cut detection off. The grayscale comparison uses libjxl at distance 0 and effort 9. Each slice is a separate image in an uncompressed ZIP. Timings include the wrapper operations. These records were reused without rerunning either codec. Timing comparisons across sessions are less controlled than the paired FFV1 runs.

**Reading the totals.** Savings = 100 × (1 − sum of RC7 bytes / sum of reference bytes). Extra decode time = 100 × (sum of RC7 seconds / sum of reference seconds − 1). Throughput divides total frames by summed median seconds. All elapsed comparisons include output. A CPU-second is one second charged to one logical processor. The ratio of CPU seconds to elapsed seconds estimates concurrent utilization across the process, including the runtime. It cannot isolate cache, storage or scheduler effects.

## 13. Results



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



## 14. Comparison charts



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



## 15. Reproduction and data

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

- [Operating guide](BEGINNERS-GUIDE.md) · [PDF](BEGINNERS-GUIDE.pdf)
- [Technical manual](TECHNICAL-MANUAL.md) · [PDF](TECHNICAL-MANUAL.pdf)
- [Format and packet specification](FORMAT_CURRENT.md) · [Supported layouts](FORMAT50-UPDATE.md)
- [Benchmarks](BENCHMARKS.md) · [PDF](BENCHMARKS.pdf) · [Median results](evidence/summary.csv)
- [Seven longer 1080p videos](VIDEO-386.html) · [PDF](VIDEO-386.pdf) · [CSV](VIDEO-386.csv)
- [8K supplement](8K.md) · [PDF](8K.pdf) · [Trials](8K-RUNS.csv)
- [Release notes](RELEASE-NOTES.md) · [Project](PROJECT.md) · [Build record](BUILD_RESULT.txt)
- [Evidence guide](evidence/README.md) · [Raw input manifest](evidence/inputs.csv) · [Third-party notices](THIRD_PARTY.txt)
