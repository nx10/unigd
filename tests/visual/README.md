# Visual regression suite

Checks that every unigd renderer draws what R asked for, by comparing each
renderer's output against a trusted reference device. It is excluded from the
package build (`.Rbuildignore`), so CRAN never runs it.

## How it works

1. **Cases** (`cases.R`): small deterministic plots, one feature each (line
   types, fill rules, text rotation, rasters, clipping, ...). Cases that use
   graphics engine features unigd does not implement yet (gradients, patterns,
   clip paths, masks, groups, glyphs) are marked `expect = "unsupported"`; their
   status is reported, never counted as a failure. `known` tags a case with
   known bugs per renderer so the report can tell expected from new failures.
2. **Reference**: each case is drawn with `ragg::agg_png()` at the same size
   (1 unit = 1/72 in) and `--scale` (default 2x).
3. **Outputs**: the case is drawn once on a `ugd()` device and rendered with
   every renderer from `ugd_renderers()`. Vector output is rasterized:
   - SVG, SVGZ (and portable variants): rsvg, plus headless Chrome via
     chromote for `svg` and `svgp` (the SVG is shown in an `<img>`, like in
     httpgd's client);
   - PDF, PS, EPS: Ghostscript with fill adjust off, so hairlines are not
     widened to whole pixels (`pdftools` for PDF when Ghostscript is
     missing);
   - TikZ: wrapped in a `standalone` document, compiled with lualatex (or
     pdflatex) and rasterized with Ghostscript; skipped without LaTeX. Text is
     typeset by LaTeX, so text-heavy TikZ cases always differ;
   - JSON: draw calls are replayed on ragg (`R/replay.R`), so missing or wrong
     fields show up as pixel differences. JSON, meta and strings output also
     get structural checks (valid JSON, required fields, expected strings).
4. **Compare** (`R/compare.R`): premultiplied RGBA images are box blurred by
   `scale` pixels and diffed; the score is the percentage of pixels that still
   differ by more than 20%. ok is at most 0.5%, minor at most 2%. Two more
   checks make a result at least minor, so small real defects are not lost in
   a large image: a solid block of differing pixels (4 * scale + 1 px
   square), and unblurred pixels that lie outside the other image's value
   range within `scale` px (a removed or added hairline, which blurring would
   dilute). An output whose size differs from the reference by more than one
   pixel gets the status `size`, with the content status next to it. A
   self-test on synthetic images (`R/selftest.R`, also `--selftest`) runs
   first and stops the suite if the comparison misses a removed thin line or
   flags a 1 px shift.
5. **Report**: `index.html` with a case x renderer grid (reference, output,
   diff, score), a summary per renderer, known bugs and their visibility, and
   the results to look at: differences no known bug explains plus everything
   that got worse than the baseline. Warnings are captured per case (reference
   and unigd drawing) and per cell (rendering, rasterizing) and shown next to
   them instead of on the console. Also `results.csv` and `summary.md`.

## Running locally

```sh
R CMD INSTALL .
Rscript tests/visual/run.R                      # report in tests/visual/_report
Rscript tests/visual/run.R --cases='^text_' --renderers=svg,png
```

Required R packages: ragg, png, jsonlite. Optional: rsvg, chromote (needs
Chrome), tiff, pdftools, textshaping. Optional tools: Ghostscript (`gs`, or
`gswin64c` on Windows) and lualatex or pdflatex with the pgf and standalone
packages. Point to them with `UNIGD_VISUAL_GS` and `UNIGD_VISUAL_LATEX` if they
are not on `PATH`. Missing tools mark the affected columns as skipped.

Options: `--out=DIR`, `--cases=REGEX`, `--renderers=a,b`, `--scale=N`,
`--jobs=N`, `--timeout=SECONDS`, `--no-chrome`, `--update-baseline`,
`--strict`, `--selftest`.

Cases run in callr worker processes (`--jobs`, default: number of cores, at
most 8); each worker has its own devices and Chrome session. A worker that
crashes or exceeds `--timeout` (default 300 s per case) costs only its case,
which is reported as `error`; the worker is killed with its child processes
(Ghostscript, LaTeX, Chrome), the case's partial outputs are removed and the
worker is replaced. If no worker can be started, the remaining cases are
reported as errors. Ghostscript, LaTeX and each Chrome call have their own
60 s limit, and a failed Chrome call restarts that worker's Chrome session. `--jobs=0`, or a missing callr, runs
everything in the main process: easier to debug, but a crash ends the run.
Every listed column is reported; a renderer missing from `ugd_renderers()`
(for example a build without Cairo) gives `error` cells.

## Baselines

Scores depend on fonts and library versions, so baselines are per platform
(`baselines/<sysname>.csv`, produced by `--update-baseline`). They store the
status, content status, differing pixels, unblurred (sharp) pixels and blob
centers of every result, including the structural checks. A result regressed
when its status or content status got worse (ok, then
minor/warn/unsupported, then diff/fail/size, then error/skipped/missing), or
when a measure grew beyond its margin: differing pixels by max(one blob, 10%),
sharp pixels by max(two blobs, 10%), blob centers by max(4 * scale + 1, 10%).
One blob, (4 * scale + 1)^2 px, is the smallest defect the comparison is
designed to report; the 10% absorbs proportional drift when a tool update
moves every differing pixel a little. Tracking the measures separately means
a new small defect in a cell that is already minor or diff still regresses.
Improvements use the same margins.
A known bug explains a result only up to its baseline: a tagged result that
got worse is listed with the unexplained ones. `--strict` exits non-zero on
regressions; CI does not use it yet, so the workflow only fails when the
harness crashes.

To refresh the Linux baseline, run the suite on Linux with
`--update-baseline`, or convert `results.csv` from a CI run's `visual-report`
artifact, and commit `baselines/linux.csv`:

```sh
Rscript -e 'source("tests/visual/R/baseline.R")' \
  -e 'write_baseline(read.csv("results.csv"), "tests/visual/baselines/linux.csv")'
```

## Adding a case

Add a `vcase()` to `cases.R`. Keep it small, deterministic (`set.seed()` if
random) and focused on one feature. Add `strings` when the case draws text, and
`known` when it is meant to expose a known bug.
