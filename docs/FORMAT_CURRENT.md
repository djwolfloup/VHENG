# Format 80 archive reference

The five-byte signature describes the packet layout. The sixth byte identifies Format 80. Numeric fields below are unsigned little-endian. The current reader checks the signature against the dimensions and FFmpeg pixel-format name.

| Offset | Bytes | Field |
|---|---:|---|
| 0 | 5 | ASCII layout signature |
| 5 | 1 | Decimal 80 (hex 50) |
| 6 | 4 | Width |
| 10 | 4 | Height |
| 14 | 1 | Pixel name length N, 1–127 |
| 15 | N | Canonical pixel name without a terminator |
| 15 + N | 4 | Time-base numerator |
| 19 + N | 4 | Time-base denominator |
| 23 + N | 8 | Frame count |

## Layout and stream selection

| Coding family | Single primary region | Four primary regions | Split chroma |
|---|---|---|---|
| Byte and storage rows | V1166 | V4166 | V4167 |
| Ten-bit | T1166 | T4166 | T4167 |
| Grayscale depth | D1C17 | D4C17 | — |
| Other words | W1P08 | W4P08 | — |

Both dimensions must reach 32 pixels to split the primary plane. Each split coordinate is 16 × floor((dimension + 16) / 32). Region order is upper left, upper right, lower left, lower right. Eligible three-plane full-resolution planar YUV uses the primary horizontal boundary to divide each secondary plane. Other secondary planes stay whole.

## Group framing

Starting at offset 31 + N, each group has an eight-byte payload length followed by the payload. Groups contain up to 48 frames. The last group takes the remaining frame count. The selected layout controls group flags, packet length fields, distribution maps and optional extension data. Frame records carry prediction maps, motion information where used, and region value packets. A decoder must derive geometry before interpreting packet roles.

Eligible colour regions with widths divisible by 16 use staggered reconstruction. Each successive row trails the previous row by two columns. The decoder handles the edges and incomplete final band explicitly. Magnitude, sign and prediction-pair states must be consumed in the writer's order. Never change the version byte to migrate a file.

## Implementation map

The matching source is the executable specification for packet ordering, transition tables, clipping and integer rounding. Start with read_header and the group reader in reader/VHENG_Spatial.cpp, detail/spatial/Layout.hpp and reader/detail/spatial/Values.hpp. Wave166.hpp defines staggered consumption. The writer is in VHENG_Spatial.cpp and detail/spatial/Values.hpp. The tests include archive digests, invalid input checks and partial groups.

[Layout inventory](FORMAT80-UPDATE.md) · [Technical manual](TECHNICAL-MANUAL.md)
