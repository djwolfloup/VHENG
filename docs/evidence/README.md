# Reproducing the report

Run **python verify.py** from this folder with Python 3.10 or newer. It checks the recorded source and restoration digests, trial counts, frozen executable identity, RC8 archive consistency, medians and totals. It does not re-encode source video. Original footage is excluded.

Use inputs.csv for the layout and source digest. For a new test, obtain the matching raw sequence and run the CLI with the recorded dimensions, pixel format and rate. Time each operation separately and hash the restored file outside the timer. Use a new destination each time.

runs.csv contains bytes, seconds, CPU seconds, cycles and peak working-set bytes where available. The tool column identifies the executable. summary.csv reports medians. totals.csv sums those medians within each scope. Blank fields indicate unavailable counters. See environment.txt for the test system.

TV3 has two provisional x264 Placebo records. This pair is excluded from aggregate results.
