# VHENG · Engineering summary

**Format 50 · Windows x64 · User build F829E00B · 18 December 2026**

Executable SHA-256 `f829e00b6ae3efff4d00172483fbde3c5ae6c87cdb1bbb00f378503635adbd66`

VHENG is a lossless codec for decoded video samples and grayscale sequences. It writes a `.vheng` archive and restores the samples as tightly packed raw frames. The program selects an input layout once, encodes groups of up to 48 frames independently and writes them in order.

Keep the original media for audio, subtitles, other tracks, rotation information and the original container. Compare a raw source directly with the restored file. For a container, compare with the active samples from the same source decoder.

## Development and validation

The project used AI-assisted implementation and analysis. Human decisions set the reconstruction target, acceptable processing cost, test inputs and adoption criteria. A change to prediction affects the error sequence. A change to entropy coding can reduce the cost of the same errors. The development process examined those mechanisms separately and used whole archives to measure their combined effect.

Format 50 uses causal spatial prediction and optional previous-frame tiles. Earlier experiments with general rectangle discovery, long-range reference searches and adaptive cuts are outside this encoder. The adopted design keeps independent groups of 48, a final partial group, previous-frame references within each group and a reversible table option for grayscale data.

Changes to storage mapping or instruction syntax require a matching reader and a verified native round trip. Performance-only changes also use byte comparisons to detect a changed choice or coding history. SIMD development compared interior tiles and boundary cases with the portable implementation. Regression tests include malformed input and the 49-frame demonstration. Timing runs use the installed application.

The reader verifies group bounds and packet consumption. An archive can still change into another legal archive. Retain a trusted digest of the native sequence if long-term verification is required. The application stores active image samples. Medical reconstruction in these tests does not validate clinical metadata, anonymization or diagnostic suitability.

## Full comparison set


| Reference | Smaller files | VHENG bytes | Reference bytes | Saved |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 55/55 | 6,611,227,866 | 6,916,615,631 | 4.42% |
| x264 | 48/48 | 6,309,073,551 | 7,211,155,420 | 12.51% |
| JPEG XL 9 | 5/7 | 302,154,315 | 310,550,206 | 2.70% |


| Reference | VHENG encode | Ref. encode | VHENG decode | Ref. decode |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 212.526 | 123.020 | 227.094 | 123.747 |
| x264 | 204.842 | 188.792 | 219.082 | 67.222 |
| JPEG XL 9 | 7.683 | 600.421 | 8.012 | 31.423 |

Times are sums of per-input medians in seconds. Each row uses only the inputs tested with that reference. Smaller files counts strict VHENG wins. Savings use total reference bytes as the denominator.

## UVG subset

Compared with FFV1, VHENG used 1.24% fewer bytes, took 16.4% more time to encode and took 19.9% more time to decode. Compared with x264, VHENG used 7.71% fewer bytes, took 29.4% less time to encode and took 112.9% more time to decode.


| Reference | Smaller files | VHENG bytes | Reference bytes | Saved |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 6/6 | 3,651,429,522 | 3,697,372,784 | 1.24% |
| x264 | 6/6 | 3,651,429,522 | 3,956,561,238 | 7.71% |


| Reference | VHENG encode | Ref. encode | VHENG decode | Ref. decode |
| --- | ---: | ---: | ---: | ---: |
| FFV1 | 70.074 | 60.177 | 64.769 | 54.019 |
| x264 | 70.074 | 99.202 | 64.769 | 30.418 |

Times are sums of per-input medians in seconds. Each row uses only the inputs tested with that reference. Smaller files counts strict VHENG wins. Savings use total reference bytes as the denominator.


| Codec | Total bytes | Encode (fps) | Decode (fps) |
| --- | ---: | ---: | ---: |
| VHENG | 3,651,429,522 | 51.37 | 55.58 |
| FFV1 | 3,697,372,784 | 59.82 | 66.64 |
| x264 | 3,956,561,238 | 36.29 | 118.35 |

Throughput divides 3,600 frames by the sum of the six median times. The source rate of 120 fps describes playback. The benchmark processes files as fast as each program permits.

The comparison uses calibrated settings and locally measured processes. It does not measure camera capture, original-container reconstruction or simultaneous multi-file workloads. The AVX paths use the same file grammar. No CPU utilization or per-stage instrumentation was enabled. Differences between 96- and 600-frame inputs can reflect both content and parallelism.

See the [operating guide](BEGINNERS-GUIDE.html), [technical manual](TECHNICAL-MANUAL.html), [trial data](evidence/runs.csv) and [benchmark methodology](BENCHMARKS.html).

