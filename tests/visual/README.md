# Visual regression suite

Draws each case in `cases.R` with a reference device (ragg) and with every
unigd renderer, rasterizes vector output (rsvg, headless Chrome, Ghostscript,
LaTeX), compares the images and writes an HTML report. JSON output is replayed
on ragg; JSON, meta and strings output also get structural checks. Scoring is
explained in `R/compare.R` and `R/baseline.R`. The suite is not part of the
package build, so CRAN never runs it.

## Running

```sh
R CMD INSTALL .
Rscript tests/visual/run.R                      # report in tests/visual/_report
Rscript tests/visual/run.R --cases='^text_' --renderers=svg,png
```

Required R packages: ragg, png, jsonlite. Optional: rsvg, chromote, tiff,
pdftools, textshaping, ggplot2, callr. Optional tools: Ghostscript and lualatex
or pdflatex with pgf and standalone (`UNIGD_VISUAL_GS`, `UNIGD_VISUAL_LATEX`
if not on `PATH`). Missing ones mark their columns as skipped. Options are
listed at the top of `run.R`.

## Baseline and CI

`baselines/linux.csv` holds the result of every case and column on Linux.
CI (`.github/workflows/visual.yaml`) runs the suite with `--strict`, which
fails when a result regressed, went missing or has no baseline row (a new
case). Improvements are only reported, since the toolchain (Chrome, ragg,
Ghostscript) is not pinned; refresh the baseline when you see them.

In isolated (callr) runs, a case whose results include a transient error (a
tool or the case timed out, its worker died or could not run it) is run once
more before the comparison, at most 10 cases per run. Deterministic errors,
such as a missing renderer or page, are not retried. Retried cases are listed
in `summary.md`, and their notes keep the first error ("passed on retry: ...").

When a PR changes output on purpose or adds a case, refresh the baseline in
the same PR:

1. Download the `visual-report` artifact of the failing CI run and check the
   changed cells in `index.html`.
2. Convert its `results.csv` and commit the new baseline:

   ```sh
   Rscript -e 'source("tests/visual/R/baseline.R")' \
     -e 'write_baseline(read.csv("results.csv"), "tests/visual/baselines/linux.csv")'
   ```

On Linux, `--update-baseline` writes the file directly.

## Adding a case

Add a `vcase()` to `cases.R`: small, deterministic (`set.seed()` if random)
and focused on one feature. Add `strings` when it draws text, and `known` when
it exposes a known bug. Then refresh the baseline, or CI fails.
