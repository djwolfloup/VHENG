# Changes in Format 80 RC8

Windows x64 · Pre-release · 30 December 2026

**46% less CPU time to decode than FFV1 Fast-32.** Across 55 non-8K inputs, VHENG used 366.42 CPU seconds versus 679.25 for FFV1. Across two 8K recordings, it used 48.07% less CPU time. Lower CPU demand could reduce energy use during repeated restoration. Electrical power and energy were not measured.

VHENG archives decoded video and grayscale samples and restores tightly packed raw frames. Keep the original file for audio, subtitles, container metadata, timing details and any calibration or clinical information.

## Changes since RC7

- The encoder writes eligible colour residuals in the order the decoder consumes them. It maintains prediction prices in raster order to preserve motion decisions.
- The decoder processes eight staggered rows at a time on eligible colour regions. Paired prediction outcomes, compiled magnitude distributions and adaptive signs reduce serial work.
- Full-resolution planar three-component YUV can split each chroma plane into two regions. Subsampled chroma keeps one region per plane.
- Native ten-bit and grayscale paths use wider magnitude distributions. Grayscale retains native and palette prediction modes.

## Measured performance

Across 55 non-8K inputs, summed median decode time fell from **89.82 s in RC7 to 42.04 s in RC8**. Archives grew 1.53% against RC7. Against FFV1 Fast-32, RC8 used 3.64% fewer bytes and 18.07% less decode time. Encoding took 2.51 times as long as FFV1. These measurements describe one Windows system.

All 281 RC8 round trips across 57 inputs restored the expected raw SHA-256. On the two 8K recordings RC8 used 9.38% fewer bytes and 29.42% less decode time than FFV1 Fast-32. Lossless x264 Ultrafast still decoded sooner.

**Compatibility.** Use Windows x64 with AVX2, BMI2 and POPCNT for this build. Keep the matching reader for every previous archive, including [Format 50 RC7](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc7). RC8 writes and reads Format 80. To migrate, restore with the original reader, confirm the layout, encode a new archive and compare the two raw outputs before retiring anything.

The ongoing goal is to reduce decode time and processor work while preserving compression. [Benchmark methods](https://djwolfloup.github.io/VHENG/BENCHMARKS.html) · [8K results](https://djwolfloup.github.io/VHENG/8K.html) · [Getting started](https://djwolfloup.github.io/VHENG/BEGINNERS-GUIDE.html)

Independent review is welcome. Please [report issues](https://github.com/djwolfloup/VHENG/issues) with the CPU, input layout, command and expected result. Remove sensitive details before sharing. [The author](https://github.com/djwolfloup) is available for hire in software development, data management and automation.

[Earlier release history](https://github.com/djwolfloup/VHENG/releases)
