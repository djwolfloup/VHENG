# Operating guide

VHENG Format 80 RC8 · Windows x64

VHENG archives decoded video and grayscale samples and restores tightly packed raw frames. Keep the original file for audio, subtitles, container metadata, timing details and any calibration or clinical information.

**Compatibility.** Use Windows x64 with AVX2, BMI2 and POPCNT for this build. Keep the matching reader for every previous archive, including [Format 50 RC7](https://github.com/djwolfloup/VHENG/releases/tag/format50-rc7). RC8 writes and reads Format 80. To migrate, restore with the original reader, confirm the layout, encode a new archive and compare the two raw outputs before retiring anything.

## 1. Check the Windows download

Download the Windows ZIP and SHA256SUMS.txt from the same release. Compare the ZIP digest before extracting. After extraction, run the remaining commands from the folder containing the executable.

~~~powershell
Get-FileHash .\VHENG-Format80-RC8-windows-x64.zip -Algorithm SHA256
~~~

The expected executable SHA-256 is

~~~
4c6af33b324340bfb2cc3ca75013db5abc032353dd4e2a0f0573c73ac3151dee
~~~

~~~powershell
Get-FileHash .\VHENG.exe
.\VHENG.exe --version
$raw = '.\docs\checks\depth-demo-32x24-gray16le.yuv'
.\VHENG.exe --compress $raw demo.vheng 32x24 gray16le 30
.\VHENG.exe --info demo.vheng
.\VHENG.exe --decompress demo.vheng restored.yuv
if ((Get-FileHash $raw).Hash -ne (Get-FileHash restored.yuv).Hash) { throw 'Mismatch' }
~~~

Expect D1C17, 49 frames, 1,536 bytes per frame and a time base of 1/30. The included example produced 8,519 archive bytes and 75,264 restored bytes. Its last group has just one frame.

### What the comparison proves

A matching hash verifies the sequence of active image bytes. The test covers both the last complete group and the last partial group. It does not check audio or recreate a source file's container, compression, timestamps in the raw output, rotation metadata or other tracks. Keep the source file whenever any of those are required.

The program reads a video stream from a supported file or accepts headerless samples directly. A lossy source has already discarded information before VHENG receives the decoded samples. For medical and depth data, keep calibration, spatial orientation and patient metadata separately.

## 2. Compress and restore a video

Use a fresh output name for each operation. These examples run from the folder containing `VHENG.exe`.

~~~powershell
.\VHENG.exe --compress input.mov capture.vheng
.\VHENG.exe --info capture.vheng
.\VHENG.exe --decompress capture.vheng capture.raw
~~~

The first command selects and decodes a video stream. The second reads the archive header. It reports the signature, dimensions, pixel format, frame count, bytes per frame and time base. The third decodes all groups and writes active image rows consecutively. Only a full decode checks the packet data.

### Folder operation

Start `VHENG.exe` without arguments. Use **1** to select the input folder, **2** to include or exclude subfolders and **3** to select the output folder. Use **4** to review the batch. Enter **1** to confirm or **2** to return. Choose **5** in the main menu to exit. Use the command line for restoration.

The application saves folder choices under `%LOCALAPPDATA%\VHENG\settings.json`. The output folder must exist. Resolve duplicate destination names and existing outputs before starting a batch. Source files remain in place.

### Reading the status line

During a run the console refreshes the elapsed time and completed frame count on one line. Completion reports the file name, elapsed time, output bytes, compression ratio and frame count. A redirected command writes a final line for each success. Developer diagnostics are disabled in the measured executable.

The displayed compression ratio compares active image bytes with archive bytes. Lossless storage of a decoded MP4 can exceed the size of the original compressed file.

### Check a failure

PowerShell exposes the program's exit status as `$LASTEXITCODE`. A nonzero value indicates failure. Check the reported file path, output collision, raw dimensions, pixel format and available disk space. Ctrl+C or Ctrl+Break requests cancellation. A job may take time to drain. VHENG publishes a completed file after finishing its temporary output.

## 3. Supply a raw layout

A headerless file carries no reliable width, height, pixel format or frame rate. Establish these from the producer. Use `--formats` for the exact pixel name. The following command describes the 1080p Beauty input.

~~~powershell
$clip = 'Beauty_1920x1080_120fps_420_8bit_YUV.yuv'
.\VHENG.exe --compress $clip beauty.vheng 1920x1080 yuv420p 120
.\VHENG.exe --info beauty.vheng
.\VHENG.exe --decompress beauty.vheng beauty-out.yuv
Get-FileHash -LiteralPath $clip,'beauty-out.yuv'
~~~

For batch processing, add a file named `vheng-yuv.json` beside the raw inputs. A [ready-to-use map](evidence/vheng-yuv.json) lists all six UVG inputs. Each subfolder with raw inputs needs its own map. Match each full file name to its actual layout. A missing entry causes a per-file message.

~~~json
{
  "Beauty_1920x1080_120fps_420_8bit_YUV.yuv": "1920x1080 yuv420p 120",
  "studio.yuv": "1920x1080 yuv422p10le 30000/1001",
  "scan.raw": "512x512 gray16le 30"
}
~~~

### Sample counts and storage


![A 4 by 4 luma patch and the samples in each corresponding chroma plane](figures/sampling.svg)

For 1920 × 1080 yuv420p the Y plane occupies 2,073,600 bytes. Cb and Cr each occupy 518,400. A 600-frame source therefore occupies 1,866,240,000 bytes. Ten-bit planar video stores each sample in a two-byte word. Packed and interleaved layouts can have different row sizes. Use the actual storage format and byte order.

A raw file can pass the whole-frame size check and still have the wrong channel order or frame rate. A matching byte hash alone cannot validate those choices.


## 4. Keep a recoverable set

Store the executable, its DLLs, the raw layout, the original sample hash and a copy of the archive on independent storage. Test a full restore. A header inspection alone cannot establish that every packet is intact.

[Archive format](FORMAT_CURRENT.md) · [Benchmark report](BENCHMARKS.md)
