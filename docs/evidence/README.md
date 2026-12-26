# VHENG RC7 measurement files

Run `python verify.py` in this folder with Python 3. The script checks the manifest digests, recorded recovery hashes, trial counts, per-input medians, repeat archive digests for fresh runs and six packet totals. It does not rerun the codecs. Keep the two 8K files in the parent and evidence directories as supplied.

- `runs.csv` contains 605 records on 55 inputs. `../8K-RUNS.csv` contains 22 records on two larger recordings.
- `summary.csv` and `8K-summary.csv` give per-input medians. `comparisons.csv` gives matched totals and percent changes, with negative changes indicating smaller or faster RC7 results. Its subsets overlap.
- `inputs.csv` identifies the raw streams. Source URLs and identifiers are provided where available. Raw benchmark videos are not bundled. `scan-sources.csv` describes the preparation of four additional volumes.
- `packets.csv` covers 3,600 frames of UVG video. Numbering starts at zero. Mode 0 means spatial, 5 same position, 6 motion. Values are bytes. Overhead includes file and group headers in the first frame of each unit.
- `parameters.json` and `environment.txt` identify builds, codec options and timing rules. `formats.csv` lists the 251 recognized layout names. `vheng-yuv.json` supplies the UVG batch map.
- Times are elapsed seconds, CPU values are process seconds and peak memory is in bytes. Missing fields were not recorded. SHA-256 identifies raw, restored and archived files. The exact flag concerns restored samples. The JPEG XL wrapper can vary across runs. Its complete size is charged.
- RC7 and FFV1 Fast-32 used three trials each. x264 and JPEG XL used five stored trials each. The historical 8K x264 series combines output volumes G and C. Do not use those elapsed times as a matched comparison.
