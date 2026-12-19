# VHENG Format 50 · Documentation index

The current Windows x64 release candidate is RC6, build `F4364B7A`. The benchmark reports cover the earlier RC6 build A12C2EB0. The main report covers 55 inputs. The 8K supplement covers two further videos. Use the SHA-256 in the [build log](BUILD_RESULT.txt) to confirm its identity.

| Document | Scope |
|---|---|
| [Seven 1080p videos](VIDEO-386.html) · [PDF](VIDEO-386.pdf) · [CSV](VIDEO-386.csv) | Size, speed and exact reconstruction on the seven longer 1080p inputs |
| [RC6 release notes](RELEASE-NOTES.md) | Decoder changes, compatibility and suite verification |
| [RC6 8K supplement](8K.md) | Two videos and 18 trials, excluded from the main figures |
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
