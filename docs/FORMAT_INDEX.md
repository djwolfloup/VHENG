# VHENG Format 50 · Documentation index

All documents cover the Windows x64 user executable identified by `F829E00B`. Use the SHA-256 in the [build log](BUILD_RESULT.txt) to confirm its identity.

| Document | Scope |
|---|---|
| [README](README.md) | Installation, test vector and comparison summary |
| [Operating guide](BEGINNERS-GUIDE.html) · [PDF](BEGINNERS-GUIDE.pdf) · [Markdown](BEGINNERS-GUIDE.md) | Command line, folder use, verification, input layouts, pipeline and comparison charts |
| [Technical manual](TECHNICAL-MANUAL.html) · [PDF](TECHNICAL-MANUAL.pdf) · [Markdown](TECHNICAL-MANUAL.md) | Implementation, syntax, validation, development cycle and measurements |
| [Stream reference](FORMAT_CURRENT.md) | Header, group, frame, packet and reconstruction rules |
| [Input reference](FORMAT50-UPDATE.md) | All 251 layouts, CLI examples, SIMD dispatch and build options |
| [Project summary](PROJECT.md) | Engineering approach and scope |
| [Benchmarks](BENCHMARKS.html) · [PDF](BENCHMARKS.pdf) · [Markdown](BENCHMARKS.md) | 55 inputs, 165 input and codec combinations, 495 trial records |
| [Measurements](evidence/README.md) | Input identifiers, archive composition, data dictionary and verification |
| [Build record](BUILD_RESULT.txt) | Binary identity and developer checks |
| [Dependency notices](THIRD_PARTY.txt) | Bundled libraries and notices |

The version byte is 50. Storage signatures are QB016, QQ016, QD016, QW016 and QS016. Use the matching executable for archives made by earlier development builds.

