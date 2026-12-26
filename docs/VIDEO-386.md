# VHENG · Seven longer 1080p videos

**Format 50 RC7 · Windows x64 · 25 December 2026**

Executable SHA-256 `2f37825fcc90b27c7b869ce8bdfd97efde49b44a6cadb991fdd98619c8ab5054`

Seven 1080p 8-bit 4:2:0 recordings · 3,998 frames · 398 frames from Test Video 1 and six 600-frame UVG clips.

RC7 produced the smallest file on all seven inputs. It saved 85.91 MB against Fast-32 and 322.88 MB against lossless x264. Fast-32 decoded the set in 24.37 seconds. RC7 needed 39.44 seconds, or 61.82% longer.


|Codec|Archive MB|Encode s|Decode s|
|---|---:|---:|---:|
|VHENG RC7|3,844.419|67.290|39.436|
|FFV1 Fast-32|3,930.325|23.021|24.370|
|Lossless x264|4,167.297|102.658|26.818|



|Input|Frames|RC7 MB|vs Fast-32¹|vs Lossless x264¹|RC7 s|Fast-32 s|Lossless x264 s|
|---|---:|---:|---:|---:|---:|---:|---:|
|Test Video 1|398|197.547|+6.86%|+6.26%|2.942|1.785|1.508|
|Beauty|600|782.853|+1.35%|+6.57%|6.848|4.483|4.841|
|Bosphorus|600|499.811|+2.48%|+8.37%|5.624|3.298|3.187|
|HoneyBee|600|660.645|+2.29%|+6.18%|6.317|4.016|4.213|
|Jockey|600|605.500|+1.00%|+8.53%|5.975|3.705|3.616|
|ReadySteadyGo|600|556.477|+3.34%|+5.68%|5.970|3.633|3.357|
|YachtRide|600|541.586|+1.29%|+12.23%|5.760|3.451|6.096|

¹ Positive percentages mean fewer bytes with RC7. The last three columns show median decode seconds.

Totals sum each input’s median. RC7 and Fast-32 have three fresh runs. Lossless x264 has five stored runs. Times include process startup and output. All restored hashes matched. [Measurements](VIDEO-386.csv) · [Protocol](BENCHMARKS.md)
