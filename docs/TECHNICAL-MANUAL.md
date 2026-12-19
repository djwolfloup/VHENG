# VHENG · Technical manual

**Format 50 RC6 · Windows x64 · User build F4364B7A · 18 December 2026**

Executable SHA-256 `f4364b7adabfed52b9004fc61eae6ee3bc0a6655512bd833e106b642cc0dd6f8`

VHENG is a lossless codec for decoded video samples and grayscale sequences. It writes a `.vheng` archive and restores the samples as tightly packed raw frames. The program selects an input layout once, encodes groups of up to 48 frames independently and writes them in order.

Keep the original media for audio, subtitles, other tracks, rotation information and the original container. Compare a raw source directly with the restored file. For a container, compare with the active samples from the same source decoder.

**Seven longer 1080p videos** · [Comparison and timing details](#seven-longer-1080p-videos) · [One-page PDF](VIDEO-386.pdf)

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
- [12. Benchmark protocol](#12-benchmark-protocol)
- [13. Complete-file results](#13-complete-file-results)
- [14. Comparison graphs](#14-comparison-graphs)
- [15. Data and reproduction](#15-data-and-reproduction)

### RC6 verification

On build A12C2EB0, all three runs on each of 57 inputs restored the original samples and produced repeatable archive digests. The main tables split processing times at 386 frames. The [8K supplement](8K.html) covers the two largest files separately.

## 1. Release identity and reconstruction contract

The [RC6 verification report](RELEASE-NOTES.md) identifies the tested build and sample sets.

| Stream signature | Sample domain | Group options |
|---|---|---|
| **QB016** | Independently addressable 8-bit components or an 8-bit Bayer mosaic | Primary video motion, optional same-position maps on the other planes. |
| **QQ016** | Addressable 10-bit components in 16-bit storage | Native video prediction with a group storage choice. |
| **QD016** | gray16le or gray16be | Native scan motion or spatial and same-position palette ranks. |
| **QW016** | Other addressable integer words through 16 bits | Full unsigned word prediction and video motion. |
| **QS016** | Byte rows of bit-packed, indexed, floating-point, 32-bit and irregular layouts | Video prediction in storage coordinates. No numeric conversion. |

**Reconstruction target.** Compare tightly packed raw input directly with restored bytes. For container or elementary-stream input, compare with the same decoder’s native output for the selected stream, frame order and orientation. Different source decoder versions can produce different native frames. The [input guide](FORMAT50-UPDATE.md) records the comparison for DNxHR.

The archive carries video timestamps and selected presentation fields. Decoding to a raw file emits picture data. Audio, subtitles, original container structure, arbitrary metadata and a display-rotation matrix are outside the reconstruction contract. A raw-file hash tests plane bytes. It cannot test timestamp or color-metadata preservation.

Check version 50 and require that the stored canonical FFmpeg name and five-byte signature agree with the derived layout. The current reader rejects legacy byte-row interpretations of 10-bit planar YUV. QS016 has its own explicit meaning. It cannot override the inferred route for any named layout.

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

Use the actual dimensions and rate of your sequence. Specify the exact format from `--formats`. Examples include yuv422p10le, p010le, gray16be and rgba. Check the headerless layout carefully. A wrong layout may still divide the file into an integral number of frames and pass a byte comparison. When building from an extracted source ZIP, run Build.ps1 from that directory. The bundled PowerShell checks pin the two-group demonstration to its complete demonstration archive hash. From the source root, run `python checks/range-check.py` to compare the range writer and reader with an independent arbitrary-precision integer implementation. This optional check uses Python 3 and the UCRT64 compiler.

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


![Video ingest, group encoding, ordered publication and reconstruction](figures/pipeline.svg)


The layout determines whether each frame owns byte planes or aligned 16-bit planes. Direct raw input fills these arrays. The source decoder copies or separates its active rows into the same representation. Workers take ownership of the plane they process. Native scan selection reads the words directly. An accepted palette replaces those words with ranks in place. Native ten-bit coding combines blocks of up to 32 aligned words with bitwise OR to detect upper bits. If the result exceeds 1,023, the encoder separates the upper six bits of each word in the block, preserving its low ten bits for prediction. A shifted group converts one plane at a time. On output, inverse alignment, channel interleaving and restoration of storage bits or palette levels share a physical-plane buffer.


| Stage | Work | Owner or result |
|---|---|---|
| Extract | Decode the input stream, copy active rows and capture timestamps and metadata. | Frame owns its native plane buffers. |
| Admit | Collect up to 48 frames in file order. | Each runnable group owns its references, adaptive models and output packets. |
| Classify | Check grayscale palette eligibility or classify ten-bit storage where applicable. | The group determines how subsequent frame prefixes and packet roles are interpreted. |
| Predict | Select a reference and tile map where the layout supports motion. A palette group selects one rank predictor after its spatial opening frame. | Selected instructions and any required warped reference. |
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

For video signatures QB016, QQ016, QW016 and QS016 each frame starts with one command byte. At group entry it must be exactly 128. On later frames bit 7 is clear. Bits 0–2 select luma mode 0, 5 or 6. Values 1–4 and 7 are invalid. Bit 3 indicates a map for plane 1, bit 4 for plane 2 and bit 5 for plane 3 if present. A bit naming an absent plane is invalid. Bit 6 is reserved and must be zero.

After the command and frame metadata, read the vector field for mode 6 only. Read a first-plane map in modes 5 and 6. Then read each indicated secondary map in ascending plane order. Each field and map has a four-byte little-endian length. Value packets follow in plane order. For example, a three-plane frame with command 29 uses luma mode 5, no field, and three maps. Command 30 adds a luma field before those maps. Neither command changes the stored dimensions or sample precision.

## 6. Native-word prediction and storage

**Wide video.** QW016 uses the full 0–65,535 storage range with 16 magnitude orders, the standard video search and maps, and the base zero probabilities. The first threshold has separate spatial and temporal histories. The helper represents each of nine sign contexts with 17 possible neighbouring error widths, including width 16. The scan-specific palette selection applies only to QD016.

**Shared video policy.** QQ016 uses the same luma motion syntax as QB016 with ten magnitude orders, 16-bit storage and an upper prediction bound of 1,023. Each chroma plane may independently use a previous-frame map. Orders 8 and 9 start at equal odds and have no fitted tie adjustment. Prediction differences, corrected sums, interpolation and scoring remain wide.

**Precision at group entry.** For all QQ016 formats, test all normalized words across all planes for membership in the set 0, 4, 8, …, 1,020. Stop on the first word with any bit from mask 0xFC03 set. If all qualify, signal storage mode 2 and use the byte video routine on words divided by four. Every prediction and history uses those byte values. The decoder multiplies by four only for native output. No rounding occurs. Any set low bit or upper storage bit disqualifies the entire group. If the group fails this test, use the ten-bit routine with base mode 0 for clean storage or base mode 1 when upper bits must be recorded. Adding the gradient flag produces byte 4 or 5 respectively.

**Group gradient scale.** For a native ten-bit group, encode the opening luma plane at the ordinary and four-level gradient scales. Compare the combined zero and nonzero packet lengths. A strict saving selects the four-level scale and retains its probability history. Otherwise retain the ordinary result. Bit 2 of the storage byte signals the winning scale. The bit affects only the luma gradient and activity classes. All sample values and errors retain their full precision. Shifted-byte groups skip this comparison.

**Native depth.** The opening command is 128 for native words, 192 for spatial ranks or 193 for same-position ranks. Later native frames carry command 0 for spatial or 2 for quarter-pixel prediction on selected tiles. Command 2 carries a length-prefixed vector packet and then a length-prefixed tile map after the metadata. Palette continuations follow the opening command and omit the command byte.

On temporal tiles add the median of causal reference differences to the selected reference and clamp to the native sample range. Each plane carries a zero packet followed by an error packet. A ten-bit group with nonzero upper bits has a third packet per plane, either empty or one byte per sample in raster order. Each byte is in 0–63. Restore these upper bits after reconstructing the ten-bit values.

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

For both palette commands, a four-byte little-endian byte count and a table follow the opening frame metadata. The table contains 1–4,096 strictly increasing 16-bit levels, stored as canonical little-endian base-128 differences starting from zero. Only the first difference may be zero. The decoder rejects empty tables, overflow, invalid differences and any rank outside the table. Command 193 requires at least two frames and two levels. Palette continuations carry no frame command, motion vector or tile map. Frame metadata and both value packets retain the group framing rules.

The rank of a sample is its zero-based position in the sorted table. The highest legal prediction is the last rank. Command 192 and the opener of 193 use the spatial median on ranks. With one level, every rank is zero.

For subsequent frames of command 193, subtract the preceding frame’s corresponding rank from each available left, above and upper-left rank. Predict the correction with the same causal median, using the sole available neighbour on the top and left edges and zero at the origin. Add that correction to the preceding rank at the sample position, then clamp to the legal rank interval. Apply the coded error before table expansion. Interior gradients use the compensated neighbourhood. The zero model keeps the palette activity rule in section 8.

After a complete rank plane has been reconstructed, the decoder may reuse the preceding plane’s storage for expanded output. The current ranks become the next reference. A group never reads the preceding group’s ranks. Native words are written in the byte order of the named grayscale format.

### Encoder selection

Discovery stops at the 4,097th distinct word and selects native coding. A single level selects a spatial palette. For 2–4,096 levels, the encoder evaluates the same set of up to eight 16×16 tiles per frame for all three choices. The deterministic sample takes one tile from each equal-count stratum of the raster tile list, clips partial edge tiles and weights each cost by the number of tiles in its stratum.

The estimate charges twice the bit width of the absolute error, with zero cost for an exact prediction. Native coding takes the cheaper of the spatial and same-position estimates per tile. Each palette alternative uses one prediction rule for the entire group after the spatial opener. Tied palette costs favor spatial prediction. The table charge includes the entire delta-coded payload and its four-byte length.

If same-position ranks win against spatial ranks, two safeguards apply. On changed interior samples, compare the sign of the native change with the signs of the preceding frame’s centered horizontal and vertical differences. Accumulate signed agreements per axis per tile. Add the larger absolute axis sum from each tile. If three times this total exceeds the number of changed samples with a nonzero slope, or eight times the table charge exceeds the same-position residual estimate, reject the same-position choice. In that case use spatial ranks only if their estimate including the table strictly beats native coding.

Otherwise choose the cheaper palette method when its estimate plus the table is below the native estimate. For estimates at most 1% above or equal to native, the palette can still win if at least 16 sampled non-opening tiles express a preference and at most one in 32 of those votes disagrees with the selected palette predictor. The remaining groups use native coding. The estimate requires no competing complete encodes.

For example, native levels 0, 1000 and 1005 become ranks 0, 1 and 2. Predicting rank 1 for a sample of rank 2 produces error +1. Decoding that error restores rank 2, then the table returns exactly 1005. A group with 457 levels has a maximum coded rank of 456. Increasing the reader ceiling to 4,096 leaves that group’s prediction and error bounds at 456.

### Index example

For sorted levels [0, 1000, 1002, 4095], the transmitted deltas are [0, 1000, 2, 3093]. An input row [1002, 1000, 1002] becomes [2, 1, 2] with upper bound three. Summing the deltas and indexing that table recovers each original word. In the extreme case of one level, the table determines every sample. A group with 457 levels uses the interval 0–456 even though the admission ceiling is 4,096.

## 8. Raster prediction, zero decisions and nonzero errors

Only first-plane video encoding keeps the additional pooled probabilities that price later tiles. The asynchronous luma writer, synchronous plane writer and reader use one bounded magnitude and sign implementation. The range writer appends bytes directly to its packet and resolves each pending carry before releasing the corresponding run. A row of prior error flags, sign and size classes is reset for each plane image and its allocation is reused within a group. Empty error batches require no worker submission.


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

For example, A = 10 with one immediate miss and two D4 misses gives S = 6. The next decision uses the third probability at the same base index. The decoder derives the band before it reads the current bit. QD016 and QW016 use the base zero model directly.

### Coding a known miss

For prediction P and inclusive ceiling U, the negative and positive room are P and U−P. Let M be the larger room. The legal absolute error m lies between 1 and M. Start at order e = 0 and ask whether m reaches T = 2^(e+1) while T ≤ M. A yes advances e. A no ends the threshold sequence. No bit is emitted when the bound already rules out the next threshold.

| Decision | Context within the absolute gradient key |
|---|---|
| First plane, T = 2 | Spatial or temporal mode and the larger left/above error class. Byte and ten-bit video paths further distinguish A ≥ 8. |
| First plane, T = 4 | Larger left/above error class. |
| First plane, T ≥ 8, and every threshold on other planes | One of three classes for the larger absolute neighbour error N, namely N < T, T ≤ N < 2T, or N ≥ 2T. |

The early classes are 0, 1, 2–3 and ≥4. Each column stores the bit width of the absolute prediction error. This makes both the early classes and the later threshold comparisons available from the same row. The first-plane decoder uses the main slots for the quieter spatial case. The video writer maintains separate coding slots while continuing to update pooled probabilities for detailed tile pricing. Depth selection uses its own deterministic tile score.

After the last threshold, start at 2^e. Visit suffix weights from 2^(e−1) down to one. Skip a weight if adding it to the current partial value would exceed M. Otherwise read one bit from the absolute-key and suffix-position bank. A set bit adds the weight. For example, if M = 5 and the magnitude has reached four, the weight two is impossible. Only the last bit separates four from five.

### Error direction and sign

Infer the sign when the magnitude fits on only one side of P. Otherwise use a sign context with the current absolute key and order. Write l and t for the signs of the reconstructed left and above errors, each in {−1, 0, +1}. Define direction as −1 for negative K and +1 otherwise. The sign slot is 4 + direction × (l + 3t). These nine slots distinguish the two neighbours independently and share mirrored gradient situations.

The label is one when the actual error is negative, inverted if the expected direction is negative. On the first plane, two matching nonzero neighbour signs establish that direction. In every other case use the gradient direction. A spatial first-plane interior with L = T, D different from L and P = L uses the fitted odds from TieOdds.hpp for orders below eight. The index is 2 × (8 × abs(K) + e) plus the indicator for matching nonzero signs. With odds W, underlying counts z and o give the temporary zero count round(1023 × 65536z / (65536z + Wo)), clamped to 1–1022. The other count completes the total of 1,023. Unity odds use the original pair directly. Only the underlying pair keeps the observed label for subsequent samples.

### RC6 decoder implementation

The first plane of 8-bit and 10-bit video uses one lookup for the two diagonal gradient contributions. Each entry contains the weighted diagonal term for the error key and the corresponding term for the zero key. Both keys reuse the axial terms. Border contexts and the causal neighbourhood are unchanged.

For a known nonzero video luma error, the first magnitude decision distinguishes one from at least two. An error of magnitude one proceeds to the existing sign rule. A larger error resumes the exponent loop at the second decision. This preserves the sample bound, probability update sequence and packet order. Native 16-bit and palette decoding retain their bounded magnitude loop.

### Starting probabilities and updates

Each component begins a group with independent integer count pairs. Priors.hpp supplies packed high-nibble zero counts and low-nibble one counts. The zero banks come first, then exponent, suffix and sign priors for orders 0–7 per key, then the first-plane early-magnitude priors. Higher orders begin at 1 and 1. The two matching-sign slots 0 and 8 on the first plane start from the shared-sign priors. All three later magnitude bands begin from the same exponent prior for their key and order. Busy and quiet first-decision histories have identical starts. Zero bands inherit the same base prior.

For first-plane zero indices with F = 0, initialize the two parity cases from the same odds. Combine the two original horizontal cases at the specified vertical activity. Round the resulting zero frequency to a total of 16, limiting the zero count to 1–15. All other initial base counts are taken directly from the tables. The exact integer expressions are in detail/spatial/Values.hpp.

For each coded decision increment the selected count. At a total of 1,024, replace each count c by floor((c+1)/2). First-plane hit decisions and the first two magnitude thresholds on any plane shorten at 256 using the same rounding. Suffix and sign counts use the ordinary limit. Probability histories persist across frames within the group. Range state restarts with each packet.

RC6 stores the zero count Z and total N in two unsigned 16-bit fields. The one count is N − Z. For decoded bit b, first compute N′ = N + 1 and Z′ = Z + (1 − b) in wide arithmetic. When the threshold is reached, both original counts must round up independently. The equivalent total is floor(N′ / 2) + ((Z′ OR N′) AND 1). Compute that total before replacing Z′ with floor((Z′ + 1) / 2).

### Byte range coding and termination

The RC6 decoder inlines the arithmetic decision. It selects the lower or upper interval with an unsigned mask derived from the comparison. The interval arithmetic, bounded input cursor and termination checks are unchanged.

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

QQ016 group bodies start with a storage byte. Bits 0–1 specify clean native storage (0), native storage with upper-bit roles (1) or shifted bytes (2). Bit 2 selects scaled luma gradients in native groups only. Exactly 0, 1, 2, 4 and 5 are legal. QB016, QD016, QW016 and QS016 start directly with length-width selectors. Each role gets two bits, least-significant role first. A role identifies the plane and packet type. Its code specifies the smallest byte width of its largest packet minus one. Widths range from one through four bytes. Unused high selector bits must be zero. The last packet in each group fills the remaining bytes. Other packets carry little-endian lengths of the selected width. Vectors, maps and palette declarations use separate four-byte lengths.

Frame headers receive their fields and tile maps directly. The writer retains completed packets, measures them and publishes each group in order. Padding slots are allocated only on the first actual upper-bit payload in a group. A group has at most twelve value packet roles, including any upper-bit packets. The application writes little-endian integer fields at the specified widths. The range coder uses its own byte order as described in section 8.

One metadata selector byte immediately follows the opening command of each group. Mode 0 supplies a literal 48-byte record for every frame, including frames with an inferred command. Mode 1 supplies the opening record alone. Later frames inherit duration and all eight metadata words and add duration to the previous signed timestamp. Overflow is invalid. The encoder checks all fields across the complete group before selecting mode 1.

The 48-byte metadata record contains signed 64-bit timestamp and duration, followed by eight 32-bit fields covering color range, color primaries, transfer characteristic, matrix, chroma location, sample-aspect numerator and denominator, and interlace flags. In a palette continuation, there is no intervening command byte, so a literal metadata record begins immediately at the frame boundary.

**Worked packet layout.** A clean three-plane ten-bit group has six roles in the order Y zero, Y error, Cb zero, Cb error, Cr zero, Cr error. It uses two selector bytes at the group start. With storage mode 1 there are nine roles and three selector bytes, with a padding role directly after the error packet of each plane. A clean plane inside such a group still has an empty padding role. Only the final role of the final frame derives its length from the group boundary. A reader that omits every clean plane’s length would lose alignment.

### Group extent example

The first group starts at offset 31 + N, where N is the pixel format name length in bytes. For `yuv420p10le` the length is 11, so the first group’s length field starts at offset 42. If its unsigned value is S, the next group begins at offset 50 + S. The reader first bounds S against the file extent. Each ordinary packet consumes part of that bounded interval. The final value packet receives the remainder. In a 49-frame stream the procedure then repeats for a single opening frame.

## 10. Parallel reconstruction, throughput and memory

The index stores two 64-bit fields per group for its offset and length. Group g starts at frame 48 × g and contains min(48, frame count − 48 × g) frames. The reader derives offsets from the file size and remaining bytes, validates lengths and checks packet and group consumption. Lanes write synchronously to disjoint ranges. Parallel decoding requests sparse staging where supported. After all lanes close, VHENG checks the expected byte length, clears any sparse flag and verifies its removal before publication. On error or cancellation it discards the staged file.

The developer build adds independent input and output position checks, a tile size comparison, a check on the internally selected packet role, and a consistency check on bounded sample reconstruction. These checks have no role in the archive syntax. See [the build and validation notes](FORMAT50-UPDATE.md#developer-build).

The group limit is the smaller of the archive's group count and the count of eligible physical cores reported by Windows. Hardware threads on the same core share one group slot. Performance and efficiency cores both contribute. Plane helpers use remaining logical processor capacity within this budget. If topology cannot be queried, decoding uses one lane.

Both writer and reader use physical cores as the group budget. Eight eligible cores with sixteen hardware threads can run eight groups when enough groups exist. A 96-frame input supplies only two. Helpers can process motion bands, independent planes and ordered luma error symbols. The video error helper uses two bounded buffers. A single adaptive stream still consumes its symbols in order. Each luma buffer covers at most eight rows of miss records. At six bytes each for byte samples and eight bytes each for word samples, the maximum logical payload in both buffers together is 96 or 128 times the plane width in bytes, respectively. Each record carries the gradient context, magnitude, legal limit, packed neighbour order and sign slot, and flags. The helper consumes records in order and drains before packet termination.

For even-sized eight-bit 4:2:0, native input occupies 1.5 × width × height bytes per frame. A full 48-frame group is about 142 MiB at 1080p or 2.22 GiB at 7680×4320. Ten-bit 4:2:0 doubles this byte inventory at the same size. References, warp buffers, model state and unpublished packets add to the live working set. These calculations describe native input capacity. Measure process memory independently.

Indexing validates the group extent. Packet reconstruction additionally checks role lengths, legal commands and references, bounded symbols, palette deltas and upper storage bits. A successful parse cannot detect every possible change to otherwise legal image data. Compare native hashes for an integrity or reproducibility test.
 
### Scheduling and publication

The encoder collects frames in source order and moves complete groups into independent tasks. Reaching the group limit causes it to publish the oldest pending result before admitting another group. End of input triggers the last partial group and drains the queue in order. Until publication, later results may retain their compressed packets.

Windows CPU sets and process restrictions determine the eligible physical core count. In decoding, let G be the number of groups, C the eligible physical cores and T the logical processors reported for the process. The reader uses L = min(G, C) group lanes. Each lane can use min(plane count − 1, floor(T / L) − 1) additional plane workers. A single-plane image therefore needs no plane workers.

Encoding can overlap secondary planes with the first plane. For H logical processors available to the process according to Windows, the motion band pool is enabled above six and can use H − 6 workers. A borrowing task can claim an unused reserved role and process still-unclaimed bands until the six-role allowance is occupied. Jobs drain before their inputs are recycled. The physical-core limit controls groups. The source decoder receives H divided by four, rounded down and limited to 1–16 threads. One capacity reading at operation entry supplies the decoder, group and motion limits. The source decoder, motion workers, plane tasks and luma helper have distinct lifetimes.

The command-line application refuses an existing output. It writes a temporary file beside the intended destination and publishes a completed result. Leave enough storage for the output, including a complete raw sequence on restore. On error, inspect the return code and diagnostic before retrying with an unused destination.

## 11. Development cycle and build verification

### Development and validation

The project used AI-assisted implementation and analysis. Human decisions set the reconstruction target, acceptable processing cost, test inputs and adoption criteria. A change to prediction affects the error sequence. A change to entropy coding can reduce the cost of the same errors. The development process examined those mechanisms separately and used whole archives to measure their combined effect.

Format 50 uses causal spatial prediction and optional previous-frame tiles. Earlier experiments with general rectangle discovery, long-range reference searches and adaptive cuts are outside this encoder. The adopted design keeps independent groups of 48, a final partial group, previous-frame references within each group and a reversible table option for grayscale data.

Changes to storage mapping or instruction syntax require a matching reader and a verified native round trip. Performance-only changes also use byte comparisons to detect a changed choice or coding history. SIMD development compared interior tiles and boundary cases with the portable implementation. Regression tests include malformed input and the 49-frame demonstration. Timing runs use the installed application.

The reader verifies group bounds and packet consumption. An archive can still change into another legal archive. Retain a trusted digest of the native sequence if long-term verification is required. The application stores active image samples. Medical reconstruction in these tests does not validate clinical metadata, anonymization or diagnostic suitability.

### Implementation map

Paths below are relative to the source package. The headers in the table are in `detail/spatial` unless a root file is explicitly named.

| Source | Responsibility |
|---|---|
| Root `VHENG_UI.cpp` | Argument handling, raw filename maps, folder settings, status and cancellation |
| Root `VHENG_Spatial.cpp` and `VHENG_Spatial.hpp` | Group dispatch, video encoding, indexing, restoration, writer and public interface |
| `Source.hpp` and `PackedSamples.hpp` | Input layout, source frames and normalized components |
| `ProcessorCapacity.hpp`, `MotionRows.hpp` and `BorrowRoles.hpp` | Eligible cores, motion bands and helper capacity |
| `Motion.hpp` and `QuarterMotion.hpp` | Integer search, interpolation and fractional vectors |
| `CoarseScore.hpp`, `TilePrice.hpp` and `TileMap.hpp` | Candidate cost, close-tile decisions and map syntax |
| `NativeGroup.inc` | Native grayscale groups, table selection and rank inversion |
| `Values.hpp`, `Priors.hpp` and `TieOdds.hpp` | Causal contexts, initial counts, bounded magnitude and sign |
| `ErrorHelper.hpp` | Ordered first-plane error packet work |
| Root `VHENG_Entropy.hpp` and `IntervalSplit.hpp` | Range state, interval split and termination |
| `Simd.hpp` | Runtime selection of eligible x86 vector routines |

### Build and diagnostic boundary

Use MSYS2 UCRT64 GCC with C++20, zlib development files and nlohmann/json headers. The source build expects the matching FFmpeg SDK in `vendor/ffmpeg` and four runtime DLLs at the project root. `Build.ps1` accepts `-Compiler`, `-FfmpegSdk` and `-OutputDirectory`. By default the review build goes to `build\review`. The installation step always runs the checks, verifies the binary digest and replaces the application only after success.

~~~powershell
.\Build.ps1 -CompileChecks
.\Build.ps1 -Install
.\Build.ps1 -Sensors -CompileChecks
python .\checks\range-check.py
~~~

The installed executable uses `-O3`, `NDEBUG` and `VHENG_SENSORS=0`. The optional developer build goes to `build\sensors`. It cannot be installed through `-Install`. Both paths retain validation of external lengths, dimensions, allocation bounds, syntax, references, cancellation and publication. Only the developer path enables extra progress and internal cross-checks. No benchmark here uses that build.

### SIMD dispatch

GCC's x86 feature check includes operating-system support for the required register state. AVX-512 selection requires AVX2 and AVX-512F, BW and VL. Each kernel has its own available implementations. A processor that supports AVX-512 can still run an AVX2 kernel. The archive has no CPU-specific flag.

| Operation | Selected implementation and limits |
|---|---|
| Packed sample extraction | AVX2 for complete supported blocks. The portable loop covers tails and other CPUs. |
| Ten-bit storage inspection | Block tests and scalar tail check the same masks before model selection. |
| Integer motion search | AVX2 on eligible interior nodes. Border reads remain clipped. |
| Coarse video tile pricing | AVX2 or AVX-512 on regular interior rows. Accumulation and the cutoff stay at row boundaries. |
| Fractional scoring and warp | Shared integer bilinear interpolation. AVX2 handles eight positions and AVX-512 handles sixteen. The scalar path covers edges. |

See the [build log](BUILD_RESULT.txt) for the independent interpolation and range-coder checks. Build validation and timing trials answer different questions. The processor paths were tested separately during development. The release benchmark uses automatic dispatch.

### Regression fixture

Use the supplied demonstration after building. Run from the root with unused output names.

~~~powershell
.\VHENG.exe --compress .\checks\depth-demo-32x24-gray16le.yuv demo.vheng 32x24 gray16le 30
.\VHENG.exe --info demo.vheng
.\VHENG.exe --decompress demo.vheng restored.yuv
Get-FileHash -Algorithm SHA256 -LiteralPath .\checks\depth-demo-32x24-gray16le.yuv, .\restored.yuv
~~~

Both raw files should contain 75,264 bytes and have the same SHA-256 digest.

`5b528e42e53eb8c90178c0df68639ed28511be0722821af35b6c598a66e0566e`

This build writes 1,116 bytes for the demo. Its 49 frames exercise one full group and a final group of one frame. The archive SHA-256 is

`882d2f986f59be090e956ee42db8e93c0b32721e255a5dce598b8670bbb5f06b`

## 12. Benchmark protocol

### Measurement

The host ran Windows 11 on an Intel Core i9-11900K with eight physical cores and sixteen logical processors. Benchmark build A12C2EB0 used automatic CPU dispatch. One command ran at a time. Each timed call included startup, reads, the codec and complete file output. Source preparation, SHA-256 checks and temporary file cleanup were outside the timed calls. No stage timers were enabled.

The three rounds over the 55 inputs began at offsets 0, 18 and 36 in the input list. Each encoder call was followed by a decode into a fresh raw file. The driver required a successful exit, the expected storage signature, matching raw size and SHA-256, stable archive hashes across repetitions and the expected user executable hash.

The 49 original inputs used a nominal 30 fps. Six progressive UVG files used 120 fps, each with 600 frames at 1920 × 1080 in planar 8-bit 4:2:0. Conversions to 4:2:2 preceded measurement. The converted bytes define those sources. Sample identity excludes source container headers, audio, orientation tags and clinical metadata.

### Frozen reference measurements

The comparison uses three retained trials per input and reference codec. These commands ran in earlier sessions on the same machine. For the four scans with extra FFV1 trials, the original first three remain the comparison set. Four legacy JPEG XL records have no executable digest. Their source, restored and archive digests remain available. Stored ZIP timestamps may change archive hashes between JPEG XL trials.

The external executable was FFmpeg 9.1 full build. FFV1 used level 3, `range_tab`, context 1, four slices, GOP 48 and slice CRC disabled. H.264 used libx264, medium preset, QP 0, GOP 48 and scene-cut detection disabled. Both preserved the source pixel format and used bitexact Matroska output. The grayscale comparison used lossless libjxl distance 0 and effort 9, one image per slice in an uncompressed ZIP. JPEG XL timings include bundling or extraction. Its overhead is 92 bytes per image plus 22 bytes per ZIP. The VHENG input DLLs and the external comparison executable are distinct dependencies.

### Interpretation

Inputs with the same subject in different pixel layouts are separate files. Some helped guide development. The three-run medians describe the recorded workloads. Input size, file caching, storage and other activity can affect these readings. A new codec or hardware configuration would require a new comparison.

Test Videos 2 and 3 are excluded before grouping. The 43 shorter inputs contain 41 videos and two grayscale scans. The 12 longer inputs contain seven videos and five grayscale sequences. The [8K report](8K.html) covers its own source preparation, FFV1 slice count and destination volume.

## 13. Complete-file results

### Seven longer 1080p videos

**VHENG RC6 produced the smallest archive on all seven videos.** Across 3,998 frames, it used **1.57% fewer bytes than FFV1** and **7.63% fewer than lossless x264**.

![Total archive size and mean encode and decode seconds for the seven 1080p videos](figures/video-386.svg)

RC6 took **5.16% longer to decode than FFV1** on average across the seven videos.

#### Per-file results

RC6 size in decimal MB, percentage saved against each reference and median decode seconds for each codec.

| Video | Frames | RC6 MB | vs FFV1 | vs x264 | RC6 (s) | FFV1 (s) | x264 (s) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Test Video 1 | 398 | 197.78 | 7.22% | 6.15% | 4.570 | 6.239 | 1.508 |
| Beauty | 600 | 784.52 | 0.81% | 6.38% | 11.167 | 10.876 | 4.656 |
| Bosphorus | 600 | 500.11 | 1.80% | 8.31% | 8.876 | 7.692 | 5.827 |
| HoneyBee | 600 | 660.20 | 1.69% | 6.24% | 10.315 | 9.293 | 3.972 |
| Jockey | 600 | 606.15 | 0.34% | 8.43% | 9.722 | 8.817 | 3.625 |
| ReadySteadyGo | 600 | 557.95 | 2.56% | 5.43% | 9.524 | 8.968 | 5.989 |
| YachtRide | 600 | 542.49 | 0.42% | 12.09% | 9.192 | 8.374 | 6.350 |

With a 48-frame group limit, Test Video 1 has nine groups and each UVG input has thirteen. Either can supply work to all eight physical cores. A 96-frame clip supplies two groups. The 386-frame cutoff only sorts the results.

These are all seven videos with at least 386 frames in the main suite. The 398-frame camera recording and six 600-frame UVG clips are 8-bit 4:2:0. The comparison averages three-run medians per input on an Intel Core i9-11900K. FFV1 ran in earlier sessions on the same host. The two 8K recordings have a separate report.

[Seven-video brief](VIDEO-386.pdf) · [Per-file results](VIDEO-386.csv) · [Full comparison](BENCHMARKS.html) · [8K supplement](8K.html)

### Full benchmark suite

RC6 build A12C2EB0 completed **171 lossless round trips on 57 inputs**. Every decoded length and SHA-256 matched the native source. All three runs of each input produced the same archive length and SHA-256. The installed encoder used 48-frame groups with diagnostics off.

The main comparison covers **48 videos and seven grayscale sequences**. [Test Videos 2 and 3](8K.html) have a separate 8K report. All headline sizes, counts of wins, mean times and throughput figures below exclude them. Each FFV1, x264 and JPEG XL result comes from the frozen comparison records for the same source hash.

### Complete files

| Inputs | Reference | RC6 smaller | RC6 bytes | Reference bytes | Saved |
| --- | --- | ---: | ---: | ---: | ---: |
| All 55 | FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| Video | FFV1 | 48/48 | 6,309,073,551 | 6,572,332,326 | 4.01% |
| Video | x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| Grayscale | FFV1 | 7/7 | 302,154,315 | 344,283,305 | 12.24% |
| Grayscale | JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |

Each input contributes one complete archive per codec. Savings divide the total bytes saved by the corresponding reference total. The video and grayscale rows partition the first row. The x264 rows cover video, and JPEG XL effort 9 covers grayscale. JPEG XL was smaller on CT colonography and the 448-slice brain MRI.

### Processing time by length

Each time pair gives **encode / decode seconds per input**. For each input and codec, take the median of three encodes and the median of three decodes separately. Average those medians within a row, giving each input equal weight. The 386-frame boundary is a reporting rule. The codec still starts a group every 48 frames.

| Material | Frames | Files | RC6 (s) | FFV1 (s) | Other | Other (s) |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Video | Under 386 | 41 | 3.156 / 3.061 | 1.254 / 1.433 | x264 | 2.029 / 0.861 |
| Video | 386+ | 7 | 11.492 / 9.052 | 9.192 / 8.608 | x264 | 15.084 / 4.561 |
| Grayscale | Under 386 | 2 | 0.246 / 0.214 | 0.120 / 0.123 | JPEG XL 9 | 14.082 / 1.032 |
| Grayscale | 386+ | 5 | 1.447 / 1.247 | 1.408 / 0.895 | JPEG XL 9 | 114.451 / 5.872 |

On the seven longer videos, RC6 averaged 9.052 seconds to decode, compared with 8.608 for FFV1 and 4.561 for x264. RC6 encoded these files in less time than x264 on average. On the 41 shorter videos, both reference codecs were faster in both directions. All nine 10-bit videos are in this shorter set.

### UVG packet accounting

The archived packet counts apply to all three runs of each UVG input. Each archive matched the length and SHA-256 of the inspected file. Y zero packets record whether prediction was exact. Error packets encode nonzero magnitudes and any required sign. Cb and Cr include both packet types. Other bytes cover vectors, maps and framing.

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

## 14. Comparison graphs

Each bar uses the largest value for that input and metric as its scale. Shorter bars indicate fewer bytes or less elapsed time. Ratios divide raw bytes by RC6 bytes. Positive savings favor RC6. Times are three-run medians.

### UVG 1080p · 120 fps · 386+ frames

Each input has 600 frames. At 48 frames per group, twelve groups are full and the last holds 24 frames.


![UVG 1080p · 120 fps · 386+ frames](figures/uvg.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Beauty | 2.38× | +0.81% | +6.38% |
| Bosphorus | 3.73× | +1.80% | +8.31% |
| HoneyBee | 2.83× | +1.69% | +6.24% |
| Jockey | 3.08× | +0.34% | +8.43% |
| ReadySteadyGo | 3.34× | +2.56% | +5.43% |
| YachtRide | 3.44× | +0.42% | +12.09% |

### 8-bit 4:2:0 · Test Video 1 · 386+ frames

This 398-frame camera recording contains eight full groups and one group of 14 frames.


![8-bit 4:2:0 · Test Video 1 · 386+ frames](figures/video-tv1.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| VHENG Test Video 1 | 6.26× | +7.22% | +6.15% |

#### Test Video 1 measurements

Each trial used the same raw 1920 × 1080 source. Times include writing the complete output. Every restored file matched the original samples.

| Codec | Run | Bytes | Encode (s) | Decode (s) |
| --- | ---: | ---: | ---: | ---: |
| VHENG RC6 | 1 | 197,776,048 | 6.357 | 4.570 |
| VHENG RC6 | 2 | 197,776,048 | 6.467 | 4.547 |
| VHENG RC6 | 3 | 197,776,048 | 6.949 | 4.845 |
| FFV1 | 1 | 213,169,975 | 4.165 | 6.239 |
| FFV1 | 2 | 213,169,975 | 4.977 | 4.229 |
| FFV1 | 3 | 213,169,975 | 4.125 | 6.819 |
| x264 lossless | 1 | 210,735,591 | 6.550 | 1.508 |
| x264 lossless | 2 | 210,735,591 | 6.191 | 1.482 |
| x264 lossless | 3 | 210,735,591 | 6.387 | 1.559 |

### 16-bit · Depth and larger volumes · 386+ frames

Freiburg contains 595 depth frames. The four medical volumes have 390 to 493 slices. These comparisons cover sample arrays only.


![16-bit · Depth and larger volumes · 386+ frames](figures/volume-16.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs JPEG XL 9 |
|---|---:|---:|---:|
| Freiburg Desk | 19.83× | +53.50% | +2.70% |
| CT colonography | 2.61× | +3.58% | -1.89% |
| Lung CT | 3.07× | +11.53% | +7.64% |
| Brain MRI · 448 slices | 3.22× | +2.19% | -0.85% |
| Breast MRI | 8.82× | +18.83% | +14.09% |

### 8-bit 4:2:0 · USTC, first set · Under 386 frames

Each sequence contains two complete groups. Measured time includes starting the program.


![8-bit 4:2:0 · USTC, first set · Under 386 frames](figures/video-420-a.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Badminton | 5.27× | +1.84% | +16.04% |
| BasketballDrill | 4.68× | +3.83% | +14.85% |
| BasketballPass | 4.57× | +1.72% | +13.93% |
| BicycleDriving | 6.77× | +1.62% | +26.44% |
| Dancing | 4.84× | +10.11% | +15.37% |

### 8-bit 4:2:0 · USTC, second set · Under 386 frames

The source bytes cover one full luma plane and two quarter-size chroma planes.


![8-bit 4:2:0 · USTC, second set · Under 386 frames](figures/video-420-b.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| FourPeople | 5.02× | +9.68% | +14.68% |
| ParkWalking | 5.92× | +7.74% | +19.35% |
| Running | 4.48× | +4.61% | +10.90% |
| ShakingHands | 4.57× | +10.98% | +12.70% |
| Snooker | 6.23× | +2.80% | +17.01% |

### 8-bit 4:2:2 · USTC, first set · Under 386 frames

The ten main 4:2:2 inputs were converted from 4:4:4 before timing. Each test checks the converted source.


![8-bit 4:2:2 · USTC, first set · Under 386 frames](figures/video-422-a.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Badminton | 6.79× | +3.47% | +20.67% |
| BasketballDrill | 5.88× | +5.03% | +22.34% |
| BasketballPass | 5.85× | +3.44% | +19.84% |
| BicycleDriving | 8.45× | +3.77% | +29.50% |
| Dancing | 5.84× | +10.20% | +17.92% |

### 8-bit 4:2:2 · USTC, second set · Under 386 frames

The chroma planes have half the luma width and the full luma height.


![8-bit 4:2:2 · USTC, second set · Under 386 frames](figures/video-422-b.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| FourPeople | 6.35× | +9.67% | +18.08% |
| ParkWalking | 7.34× | +8.80% | +23.29% |
| Running | 5.65× | +5.42% | +14.60% |
| ShakingHands | 5.89× | +11.50% | +16.43% |
| Snooker | 8.10× | +4.45% | +19.70% |

### 4:2:2 · Separate conversion tests · Under 386 frames

The two 8-bit pilots use different filtering from the ten main conversions. The two 10-bit sequences use the first 96 frames of their 4:2:0 sources.


![4:2:2 · Separate conversion tests · Under 386 frames](figures/video-422-pilot.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| BasketballPass · pilot | 5.88× | +3.38% | +20.11% |
| ShakingHands · pilot | 5.91× | +11.49% | +16.54% |
| DrivingPOV | 3.85× | +9.58% | +9.83% |
| RollerCoaster | 4.43× | +6.91% | +8.85% |

### 8-bit 4:4:4 · USTC, first set · Under 386 frames

All three planes have the same dimensions. The codec receives the supplied 4:4:4 samples directly.


![8-bit 4:4:4 · USTC, first set · Under 386 frames](figures/video-444-a.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Badminton | 10.05× | +6.41% | +28.49% |
| BasketballDrill | 8.48× | +7.43% | +30.90% |
| BasketballPass | 8.55× | +6.14% | +29.18% |
| BicycleDriving | 12.52× | +6.91% | +37.65% |
| Dancing | 8.10× | +11.74% | +26.67% |

### 8-bit 4:4:4 · USTC, second set · Under 386 frames

Matching titles in different sampling layouts have different source hashes. Compare codecs within one layout.


![8-bit 4:4:4 · USTC, second set · Under 386 frames](figures/video-444-b.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| FourPeople | 9.26× | +11.68% | +26.68% |
| ParkWalking | 10.52× | +11.14% | +32.57% |
| Running | 8.16× | +7.61% | +24.31% |
| ShakingHands | 8.71× | +13.16% | +26.62% |
| Snooker | 12.04× | +7.87% | +26.14% |

### 10-bit 4:2:0 · Video · Under 386 frames

These inputs store a ten-bit sample in a two-byte word. MeridianShore contains one full group and a one-frame tail.


![10-bit 4:2:0 · Video · Under 386 frames](figures/video-10.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| Bear | 7.25× | +20.14% | +18.48% |
| DrivingPOV | 3.22× | +7.69% | +0.12% |
| MeridianShore | 3.89× | +3.96% | +7.24% |
| RollerCoaster | 3.75× | +4.34% | +1.30% |

### 10-bit 4:2:0 · Conformance clips · Under 386 frames

DBLK contains only eight frames. Startup and disk activity can dominate short trials.


![10-bit 4:2:0 · Conformance clips · Under 386 frames](figures/test-10.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs x264 |
|---|---:|---:|---:|
| DBLK | 3.41× | +17.92% | +0.26% |
| WP | 15.97× | +47.87% | +20.08% |
| WPP | 8.70× | +47.75% | +16.56% |

### 16-bit · Stanford CT and MRI · Under 386 frames

The 113-slice CT and 109-slice MR volumes use a grayscale plane. JPEG XL includes the stored ZIP.


![16-bit · Stanford CT and MRI · Under 386 frames](figures/gray-16.svg)

| Input | VHENG ratio | Saved vs FFV1 | Saved vs JPEG XL 9 |
|---|---:|---:|---:|
| CT Head · Stanford | 3.54× | +9.22% | +2.30% |
| MR Brain · Stanford | 2.46× | +4.59% | +3.98% |

## 15. Data and reproduction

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

Per-input byte counts and timings appear in the [benchmark report](BENCHMARKS.html). The [evidence index](evidence/README.md) documents all fields. Input identity and source provenance are in [inputs.csv](evidence/inputs.csv). The 49-input set includes different layouts of the same titles and two additional pilot conversions. The measurements distinguish sources by raw SHA-256.

**UVG source.** A. Mercat, M. Viitanen and J. Vanne, [UVG dataset: 50/120fps 4K sequences for video codec analysis and development](https://doi.org/10.1145/3339825.3394937), ACM MMSys, 2020. These runs use the [Ultra Video Group 1080p downloads](https://ultravideo.fi/dataset.html). The provider lists [CC BY-NC 3.0](https://creativecommons.org/licenses/by-nc/3.0/). The listed ReadySetGo sequence has the local filename stem ReadySteadyGo. This package includes measurements and source hashes. Obtain the footage from the provider.
