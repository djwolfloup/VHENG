# VHENG · Input layouts

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

## Inputs and restoration

VHENG compresses decoded video samples and grayscale sequences losslessly. It accepts video files through FFmpeg or raw frames with a declared layout. Decoding restores tightly packed image samples. Keep the original for audio, subtitles, container metadata and the original compressed stream.

The Windows x64 build recognizes 251 FFmpeg pixel layouts. These include 8-bit and 10-bit YUV in 4:2:0, 4:2:2 and 4:4:4, packed RGB and RGBA, and 16-bit grayscale. Decoder availability, geometry and actual storage determine whether a file can be read. For raw video, supply dimensions, layout and frame rate.


The five-character codes printed by `--formats` identify internal layouts. `--info` reports the signature actually stored in an archive. The binary format byte is 50. Signature selection uses the first **coding plane** after layout mapping.

| Layout | Sample organization | One region | Four regions |
|---|---|---|---|
| QB016 | Addressable 8-bit samples | A108X | A408X |
| QS016 | Opaque active bytes | A108X | A408X |
| QQ016 | 10-bit samples in words | A110X | A410X |
| QD016 | 16-bit grayscale | QD016 | X416Z |
| QW016 | Other addressable integer words | QW016 | X4W16 |

Width and height must both reach 32 samples for four regions. Verify the canonical pixel format as well as the signature. Two layouts can share a signature.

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

## Layout inventory

The following catalog is the output of `VHENG.exe --formats` grouped by internal layout. See the [CSV](evidence/formats.csv) for the original order. Recognition does not imply a benchmark or a round trip on every layout.

### QB016 · 45 layouts

`yuv420p`, `yuyv422`, `rgb24`, `bgr24`, `yuv422p`, `yuv444p`, `yuv410p`, `yuv411p`, `gray`, `yuvj420p`, `yuvj422p`, `yuvj444p`, `uyvy422`, `nv12`, `nv21`, `argb`, `rgba`, `abgr`, `bgra`, `yuv440p`, `yuvj440p`, `yuva420p`, `ya8`, `gbrp`, `yuva422p`, `yuva444p`, `nv16`, `yvyu422`, `gbrap`, `0rgb`, `rgb0`, `0bgr`, `bgr0`, `yuvj411p`, `bayer_bggr8`, `bayer_rggb8`, `bayer_gbrg8`, `bayer_grbg8`, `nv24`, `nv42`, `vuya`, `vuyx`, `ayuv`, `uyva`, `vyu444`

### QD016 · 2 layouts

`gray16be`, `gray16le`

### QQ016 · 34 layouts

`yuv420p10be`, `yuv420p10le`, `yuv422p10be`, `yuv422p10le`, `yuv444p10be`, `yuv444p10le`, `gbrp10be`, `gbrp10le`, `yuva420p10be`, `yuva420p10le`, `yuva422p10be`, `yuva422p10le`, `yuva444p10be`, `yuva444p10le`, `nv20le`, `nv20be`, `yuv440p10le`, `yuv440p10be`, `p010le`, `p010be`, `gbrap10be`, `gbrap10le`, `gray10be`, `gray10le`, `y210be`, `y210le`, `p210be`, `p210le`, `p410be`, `p410le`, `yuv444p10msbbe`, `yuv444p10msble`, `gbrp10msbbe`, `gbrp10msble`

### QS016 · 62 layouts

`monow`, `monob`, `pal8`, `uyyvyy411`, `bgr8`, `bgr4`, `bgr4_byte`, `rgb8`, `rgb4`, `rgb4_byte`, `rgb565be`, `rgb565le`, `rgb555be`, `rgb555le`, `bgr565be`, `bgr565le`, `bgr555be`, `bgr555le`, `rgb444le`, `rgb444be`, `bgr444le`, `bgr444be`, `gbrpf32be`, `gbrpf32le`, `gbrapf32be`, `gbrapf32le`, `grayf32be`, `grayf32le`, `x2rgb10le`, `x2rgb10be`, `x2bgr10le`, `x2bgr10be`, `rgbaf16be`, `rgbaf16le`, `xv30be`, `xv30le`, `rgbf32be`, `rgbf32le`, `rgbaf32be`, `rgbaf32le`, `v30xbe`, `v30xle`, `rgbf16be`, `rgbf16le`, `rgba128be`, `rgba128le`, `rgb96be`, `rgb96le`, `gbrpf16be`, `gbrpf16le`, `gbrapf16be`, `gbrapf16le`, `grayf16be`, `grayf16le`, `gray32be`, `gray32le`, `yaf32be`, `yaf32le`, `yaf16be`, `yaf16le`, `gbrap32be`, `gbrap32le`

### QW016 · 108 layouts

`rgb48be`, `rgb48le`, `yuv420p16le`, `yuv420p16be`, `yuv422p16le`, `yuv422p16be`, `yuv444p16le`, `yuv444p16be`, `bgr48be`, `bgr48le`, `yuv420p9be`, `yuv420p9le`, `yuv444p9be`, `yuv444p9le`, `yuv422p9be`, `yuv422p9le`, `gbrp9be`, `gbrp9le`, `gbrp16be`, `gbrp16le`, `yuva420p9be`, `yuva420p9le`, `yuva422p9be`, `yuva422p9le`, `yuva444p9be`, `yuva444p9le`, `yuva420p16be`, `yuva420p16le`, `yuva422p16be`, `yuva422p16le`, `yuva444p16be`, `yuva444p16le`, `xyz12le`, `xyz12be`, `rgba64be`, `rgba64le`, `bgra64be`, `bgra64le`, `ya16be`, `ya16le`, `gbrap16be`, `gbrap16le`, `yuv420p12be`, `yuv420p12le`, `yuv420p14be`, `yuv420p14le`, `yuv422p12be`, `yuv422p12le`, `yuv422p14be`, `yuv422p14le`, `yuv444p12be`, `yuv444p12le`, `yuv444p14be`, `yuv444p14le`, `gbrp12be`, `gbrp12le`, `gbrp14be`, `gbrp14le`, `bayer_bggr16le`, `bayer_bggr16be`, `bayer_rggb16le`, `bayer_rggb16be`, `bayer_gbrg16le`, `bayer_gbrg16be`, `bayer_grbg16le`, `bayer_grbg16be`, `yuv440p12le`, `yuv440p12be`, `ayuv64le`, `ayuv64be`, `gbrap12be`, `gbrap12le`, `gray12be`, `gray12le`, `p016le`, `p016be`, `gray9be`, `gray9le`, `gray14be`, `gray14le`, `yuva422p12be`, `yuva422p12le`, `yuva444p12be`, `yuva444p12le`, `p216be`, `p216le`, `p416be`, `p416le`, `p012le`, `p012be`, `y212be`, `y212le`, `xv36be`, `xv36le`, `p212be`, `p212le`, `p412be`, `p412le`, `gbrap14be`, `gbrap14le`, `y216be`, `y216le`, `xv48be`, `xv48le`, `yuv444p12msbbe`, `yuv444p12msble`, `gbrp12msbbe`, `gbrp12msble`
