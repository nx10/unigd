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
   - PDF, PS, EPS: Ghostscript (`pdftools` for PDF when Ghostscript is
     missing);
   - TikZ: wrapped in a `standalone` document, compiled with lualatex (or
     pdflatex) and rasterized with Ghostscript; skipped without LaTeX. Text is
     typeset by LaTeX, so text-heavy TikZ cases always differ;
   - JSON: draw calls are replayed on ragg (`R/replay.R`), so missing or wrong
     fields show up as pixel differences. JSON, meta and strings output also
     get structural checks (valid JSON, required fields, expected strings).
4. **Compare** (`R/compare.R`): premultiplied RGBA images are box blurred by
   `scale` pixels and diffed; the score is the percentage of pixels that still
   differ by more than 20%. ok is at most 0.5%, minor at most 2%. A solid
   block of differing pixels (4 * scale + 1 px square) makes a result at
   least minor, so small real defects are not lost in a large image.
5. **Report**: `index.html` with a case x renderer grid (reference, output,
   diff, score), a summary per renderer, known bugs and their visibility, and
   differences no known bug explains. Also `results.csv` and `summary.md`.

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
`--jobs=N`, `--no-chrome`, `--update-baseline`, `--strict`.

Cases run in parallel worker processes (`--jobs`, default: number of cores,
at most 8); each worker has its own devices and Chrome session. `--jobs=1`
runs everything in the main process, which is easier to debug.

## Baselines

Scores depend on fonts and library versions, so baselines are per platform
(`baselines/<sysname>.csv`, produced by `--update-baseline`). When a baseline
exists, the report flags results whose score rose (regressed) or fell
(improved) noticeably. `--strict` exits non-zero on regressions; CI does not
use it yet, so the workflow only fails when the harness crashes.

To refresh the Linux baseline, download `results.csv` from a CI run, or run the
suite on Linux with `--update-baseline`, and commit `baselines/linux.csv`.

## Adding a case

Add a `vcase()` to `cases.R`. Keep it small, deterministic (`set.seed()` if
random) and focused on one feature. Add `strings` when the case draws text, and
`known` when it is meant to expose a known bug.
