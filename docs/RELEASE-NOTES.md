# VHENG · Release notes

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

## Changes in this candidate

- Four independently reconstructed primary regions on eligible frames, including grayscale. Smaller planes retain a single region.
- Persistent decoder workers share the group budget. Regional probability histories continue within a group. Each group starts independently.
- Compact zero contexts on 8-bit and 10-bit primary planes. Wide samples and grayscale retain their activity models. Secondary planes use packed probability updates.
- The motion reader interpolates each displaced tile as its vector is restored. The encoder can use Direct3D 11 for video tile scoring with CPU fallback.
- Output assembly includes SIMD routines for packed layouts and palette expansion. Parallel output requests temporary sparse allocation where supported. Large outputs coordinate flushes at 128 MiB boundaries.

**Archive compatibility.** Format 50 alone does not establish compatibility. RC7 checks the stream signature and named pixel format. Keep the matching decoder for older archives and verify restored samples before migrating. Use a fresh destination for each command.

## Verification and results

All 171 RC7 runs and 171 Fast-32 runs matched the SHA-256 of their respective raw inputs. Both codecs produced one repeatable archive digest per input. The 285 reference runs also have matching restored hashes. These checks cover the 57 benchmark inputs. The format inventory is larger than the tested set.

On **55 non-8K inputs**, RC7 produced a smaller file than FFV1 Fast-32 every time. It used **5.08% fewer bytes** overall. Across 48 videos it used **12.55% fewer bytes** than lossless x264. Across seven grayscale sequences it used **2.61% fewer bytes** than JPEG XL at effort 9. The [two 8K recordings](8K.md) are reported separately.

The 55-input total was 89.82 seconds to decode with RC7 and 51.32 seconds with Fast-32. For the seven longer videos it was 39.44 and 24.37 seconds respectively. The paired FFV1 measurement is the appropriate speed comparison. Earlier x264 and JPEG XL results use separate sessions.

## Installation

Extract the Windows package with all four DLLs. See the [operating guide](BEGINNERS-GUIDE.md) for a sample round trip, [benchmarks](BENCHMARKS.md) for measured times and [format reference](FORMAT_CURRENT.md) for the new signatures.
