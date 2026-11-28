#!/usr/bin/env Rscript
# Orchestrates the unigd profiling study: one fresh R process per (case, n).
#
# Usage:
#   Rscript bench/profiling/run_all.R <out_dir> [lib] [cases] [max_n] [stages]
#     out_dir  where stages.csv and logs go
#     lib      library holding the unigd build under test (release build)
#     cases    comma list (default: all, see cases.R)
#     max_n    skip sizes above this (default: Inf)
#     stages   passed through to stage_bench.R
#
# Full study, in order (each step is independent and resumable):
#   1. Stage timings (this script; release build of unigd in <lib>).
#   2. C++ probes: probe/build_probe.R builds an instrumented copy into a
#      separate library, probe/probe_run.R runs them and writes SVG variants.
#   3. Browser: browser/browser_bench.R loads those SVGs in headless Chrome
#      and times WebGL / Canvas2D client rendering.
#   4. summarize.R <out_dir> [probe_dir] [browser_dir] writes summary.md.
#
# Needs: unigd, devoid, bench, ps, ragg, svglite, ggplot2 (+ cpp11 for the
# probe build, chromote + httpuv for the browser step).

args <- commandArgs(trailingOnly = TRUE)
out_dir <- if (length(args) >= 1) args[[1]] else "bench/profiling/results"
lib <- if (length(args) >= 2) args[[2]] else ""
script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
source(file.path(script_dir, "cases.R"))
cases <- if (length(args) >= 3 && nzchar(args[[3]])) strsplit(args[[3]], ",")[[1]] else CASES
max_n <- if (length(args) >= 4 && nzchar(args[[4]])) as.numeric(args[[4]]) else Inf
stages <- if (length(args) >= 5) args[[5]] else ""

dir.create(out_dir, showWarnings = FALSE, recursive = TRUE)
out_csv <- file.path(out_dir, "stages.csv")
rscript <- file.path(R.home("bin"), "Rscript")

for (case in cases) {
  for (n in case_sizes(case)) {
    if (n > max_n) next
    log <- file.path(out_dir, sprintf("log_%s_%g.txt", case, n))
    cmd_args <- c(shQuote(file.path(script_dir, "stage_bench.R")), case,
                  format(n, scientific = FALSE), shQuote(out_csv), shQuote(lib))
    if (nzchar(stages)) cmd_args <- c(cmd_args, stages)
    message(sprintf("[%s] %s n=%g", format(Sys.time(), "%H:%M:%S"), case, n))
    status <- system2(rscript, cmd_args, stdout = log, stderr = log)
    if (status != 0) message("  FAILED, see ", log)
  }
}

info <- list(
  R = R.version.string,
  cpu = tryCatch(system("powershell -NoProfile -Command (Get-CimInstance Win32_Processor).Name",
                        intern = TRUE), error = function(e) NA),
  time = format(Sys.time())
)
writeLines(unlist(lapply(names(info), function(k) paste(k, info[[k]], sep = ": "))),
           file.path(out_dir, "sysinfo.txt"))
