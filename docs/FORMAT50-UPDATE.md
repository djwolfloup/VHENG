# VHENG input formats and implementation notes

**Format 50 RC6 · Windows x64 · User build F4364B7A · 18 December 2026**

Executable SHA-256 `f4364b7adabfed52b9004fc61eae6ee3bc0a6655512bd833e106b642cc0dd6f8`

This reference covers the installed program. For file syntax use the [stream specification](FORMAT_CURRENT.md). See the [RC6 checks](RELEASE-NOTES.md) and the [RC6 benchmark report](BENCHMARKS.html).

## Using the build

~~~powershell
.\VHENG.exe --formats
.\VHENG.exe --compress input.mov clip.vheng
.\VHENG.exe --info clip.vheng
.\VHENG.exe --decompress clip.vheng restored.raw
.\VHENG.exe --compress source.p010 ten.vheng 1920x1080 p010le 30000/1001
~~~

Use `--info` to read the archive signature, image dimensions, pixel format, frame count, bytes per frame and time base. The time base is the unit for timestamps. A variable-rate source may have unequal intervals between frames. This command reads the header only. Use a complete decode for packet validation.

The folder menu recognizes the following video extensions.

.mp4 .m4v .mov .qt .mkv .webm .avi .mxf .nut .mj2 .ts .m2ts .mts .m2t .mpg .mpeg .m1v .m2v .mpv .vob .vro .wmv .asf .flv .f4v .3gp .3gpp .3g2 .ogv .divx .rm .rmvb .dv .dif .y4m .ivf .mjpeg .mjpg .h263 .h264 .264 .avc .h265 .265 .hevc .h266 .vvc .av1 .obu .dnxhd .dnxhr .gif .apng

These raw extensions use the existing `vheng-yuv.json` file in the same directory as the input.

.yuv .raw .rgb .bgr .rgba .bgra .gray .gray16 .i420 .yuy2 .uyvy .nv12 .nv21 .p010 .p016

~~~json
{
  "camera.p010": "1920x1080 p010le 30000/1001",
  "overlay.rgba": "1280x720 rgba 25",
  "scan.raw": "640x480 gray16be 30"
}
~~~

The raw arguments or map entry must match the actual layout. A frame size check cannot establish channel order, endianness or frame rate. Headerless files must have no interleaved headers or alignment bytes between rows. Use an explicit command-line layout for an unlisted raw extension. For an unlisted container extension, omit the layout so the linked FFmpeg libraries probe its contents. A recognized extension does not guarantee that every codec or profile in that container is decodable.

## Supported layouts

A pixel format describes the decoded samples. The file extension and source codec do not determine which internal route VHENG selects. The installed program enumerates 251 software pixel formats. The list below comes directly from `--formats`. Only a subset of these layouts has comparative timing data. Hardware-only surfaces require software frames. The layout must stay constant for the selected stream.

See the [machine-readable layout list](evidence/formats.csv) and the [stream specification](FORMAT_CURRENT.md) for dispatch and restoration.


| Signature | Layouts | Coding domain |
| --- | --- | --- |
| QB016 | 45 | 8-bit components, including packed 4:2:2 and 8-bit Bayer |
| QQ016 | 34 | 10-bit components stored in words, including P010 |
| QD016 | 2 | 16-bit grayscale, in either byte order |
| QW016 | 108 | Other addressable integer words through 16 bits |
| QS016 | 62 | Active bytes of remaining layouts, including packed bit fields, floating point and indexed images |

### QB016 · 45 layouts

`0bgr`, `0rgb`, `abgr`, `argb`, `ayuv`, `bayer_bggr8`, `bayer_gbrg8`, `bayer_grbg8`, `bayer_rggb8`, `bgr0`, `bgr24`, `bgra`, `gbrap`, `gbrp`, `gray`, `nv12`, `nv16`, `nv21`, `nv24`, `nv42`, `rgb0`, `rgb24`, `rgba`, `uyva`, `uyvy422`, `vuya`, `vuyx`, `vyu444`, `ya8`, `yuv410p`, `yuv411p`, `yuv420p`, `yuv422p`, `yuv440p`, `yuv444p`, `yuva420p`, `yuva422p`, `yuva444p`, `yuvj411p`, `yuvj420p`, `yuvj422p`, `yuvj440p`, `yuvj444p`, `yuyv422`, `yvyu422`

### QQ016 · 34 layouts

`gbrap10be`, `gbrap10le`, `gbrp10be`, `gbrp10le`, `gbrp10msbbe`, `gbrp10msble`, `gray10be`, `gray10le`, `nv20be`, `nv20le`, `p010be`, `p010le`, `p210be`, `p210le`, `p410be`, `p410le`, `y210be`, `y210le`, `yuv420p10be`, `yuv420p10le`, `yuv422p10be`, `yuv422p10le`, `yuv440p10be`, `yuv440p10le`, `yuv444p10be`, `yuv444p10le`, `yuv444p10msbbe`, `yuv444p10msble`, `yuva420p10be`, `yuva420p10le`, `yuva422p10be`, `yuva422p10le`, `yuva444p10be`, `yuva444p10le`

### QD016 · 2 layouts

`gray16be`, `gray16le`

### QW016 · 108 layouts

`ayuv64be`, `ayuv64le`, `bayer_bggr16be`, `bayer_bggr16le`, `bayer_gbrg16be`, `bayer_gbrg16le`, `bayer_grbg16be`, `bayer_grbg16le`, `bayer_rggb16be`, `bayer_rggb16le`, `bgr48be`, `bgr48le`, `bgra64be`, `bgra64le`, `gbrap12be`, `gbrap12le`, `gbrap14be`, `gbrap14le`, `gbrap16be`, `gbrap16le`, `gbrp12be`, `gbrp12le`, `gbrp12msbbe`, `gbrp12msble`, `gbrp14be`, `gbrp14le`, `gbrp16be`, `gbrp16le`, `gbrp9be`, `gbrp9le`, `gray12be`, `gray12le`, `gray14be`, `gray14le`, `gray9be`, `gray9le`, `p012be`, `p012le`, `p016be`, `p016le`, `p212be`, `p212le`, `p216be`, `p216le`, `p412be`, `p412le`, `p416be`, `p416le`, `rgb48be`, `rgb48le`, `rgba64be`, `rgba64le`, `xv36be`, `xv36le`, `xv48be`, `xv48le`, `xyz12be`, `xyz12le`, `y212be`, `y212le`, `y216be`, `y216le`, `ya16be`, `ya16le`, `yuv420p12be`, `yuv420p12le`, `yuv420p14be`, `yuv420p14le`, `yuv420p16be`, `yuv420p16le`, `yuv420p9be`, `yuv420p9le`, `yuv422p12be`, `yuv422p12le`, `yuv422p14be`, `yuv422p14le`, `yuv422p16be`, `yuv422p16le`, `yuv422p9be`, `yuv422p9le`, `yuv440p12be`, `yuv440p12le`, `yuv444p12be`, `yuv444p12le`, `yuv444p12msbbe`, `yuv444p12msble`, `yuv444p14be`, `yuv444p14le`, `yuv444p16be`, `yuv444p16le`, `yuv444p9be`, `yuv444p9le`, `yuva420p16be`, `yuva420p16le`, `yuva420p9be`, `yuva420p9le`, `yuva422p12be`, `yuva422p12le`, `yuva422p16be`, `yuva422p16le`, `yuva422p9be`, `yuva422p9le`, `yuva444p12be`, `yuva444p12le`, `yuva444p16be`, `yuva444p16le`, `yuva444p9be`, `yuva444p9le`

### QS016 · 62 layouts

`bgr4`, `bgr444be`, `bgr444le`, `bgr4_byte`, `bgr555be`, `bgr555le`, `bgr565be`, `bgr565le`, `bgr8`, `gbrap32be`, `gbrap32le`, `gbrapf16be`, `gbrapf16le`, `gbrapf32be`, `gbrapf32le`, `gbrpf16be`, `gbrpf16le`, `gbrpf32be`, `gbrpf32le`, `gray32be`, `gray32le`, `grayf16be`, `grayf16le`, `grayf32be`, `grayf32le`, `monob`, `monow`, `pal8`, `rgb4`, `rgb444be`, `rgb444le`, `rgb4_byte`, `rgb555be`, `rgb555le`, `rgb565be`, `rgb565le`, `rgb8`, `rgb96be`, `rgb96le`, `rgba128be`, `rgba128le`, `rgbaf16be`, `rgbaf16le`, `rgbaf32be`, `rgbaf32le`, `rgbf16be`, `rgbf16le`, `rgbf32be`, `rgbf32le`, `uyyvyy411`, `v30xbe`, `v30xle`, `x2bgr10be`, `x2bgr10le`, `x2rgb10be`, `x2rgb10le`, `xv30be`, `xv30le`, `yaf16be`, `yaf16le`, `yaf32be`, `yaf32le`

## Changes since the published RC4 build

The application now maps packed, interleaved and additional word layouts at ingest. It supports full-height chroma in both eight- and ten-bit 4:2:2 input. QW016 and QS016 cover other integer words and storage rows. The matched reader derives the same layout before group decoding. Version 50 alone does not establish compatibility with a different build.

The encoder can select native 16-bit coding, spatial palette ranks or same-position palette ranks per grayscale group. A sampled estimate compares all three and includes the table charge. Palette continuation frames derive their command from the opening mode. Native scans retain local quarter-pixel motion. Section 7 of the technical manual gives the exact admission rule.

The five-item folder menu keeps raw layout information in the input directory. The normal executable uses a single status line per file. With output redirected it records a completion line. The command-line form accepts an explicit raw layout. No optional predictor profile is required.

## Source decoder agreement

Earlier expansion testing covered 31 encoded inputs. Bundled FFmpeg 8.1 and external FFmpeg 9.1 gave different decoded samples for one DNxHR MXF. The archive reproduced the bundled decoder's samples. A second raw-input comparison preserved the 9.1 samples. For reproducible comparisons, give competing encoders the same raw bytes and document how they were obtained.

## Developer build

The program accepts Ctrl+C and Ctrl+Break during processing. It drains dependent work before releasing storage. Required layout, stream, packet, allocation, cancellation and publication checks remain active independently of instrumentation.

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
