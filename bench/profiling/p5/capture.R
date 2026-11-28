#!/usr/bin/env Rscript
# Draw-list study (P5), step 1: draw each case on unigd and dump the page's
# draw calls to <dump_dir>/<case>_<n>.p5d (needs the probe build).
#
# Usage: Rscript bench/profiling/p5/capture.R <dump_dir> <probe_lib> [cases]

args <- commandArgs(trailingOnly = TRUE)
dump_dir <- args[[1]]
.libPaths(c(args[[2]], .libPaths()))
script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
source(file.path(script_dir, "..", "cases.R"))
cases <- if (length(args) >= 3 && nzchar(args[[3]])) strsplit(args[[3]], ",")[[1]] else names(P5_CASES)
suppressPackageStartupMessages(library(unigd))
dump <- get("perf_p5_dump_", envir = asNamespace("unigd"))
dir.create(dump_dir, showWarnings = FALSE, recursive = TRUE)

for (case in cases) {
  for (n in P5_CASES[[case]]) {
    path <- file.path(dump_dir, sprintf("%s_%g.p5d", case, n))
    if (file.exists(path)) next
    pc <- make_case(case, n)
    ugd(width = 720, height = 576)
    t0 <- proc.time()[["elapsed"]]
    pc$draw()
    t_draw <- proc.time()[["elapsed"]] - t0
    v <- dump(dev.cur(), path)
    dev.off()
    message(sprintf("%s n=%g: %d draw calls, %d clips, draw %.2f s", case, n,
                    v[["dcs"]], v[["clips"]], t_draw))
    rm(pc)
    invisible(gc())
  }
}
