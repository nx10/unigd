#!/usr/bin/env Rscript
# Draw list memory and copy-on-write snapshot cost per case (needs a build
# with snapshot_probe.cpp, see build_probe.R).
#
# Usage: Rscript bench/profiling/probe/snapshot_run.R <out_csv> <probe_lib> [cases] [max_n]
#
# Writes case,n,draw_calls,page_bytes,median_s,min_s,snapshot_bytes:
#   page_bytes      heap the package holds for the drawn page (after the same
#                   plot was drawn once, so font and metric caches are warm)
#   median_s/min_s  time of a Page::clone() of the page
#   snapshot_bytes  heap one clone holds (20 clones, divided by 20)
# Bytes are counted by the probe's operator new, not taken from the OS.

args <- commandArgs(trailingOnly = TRUE)
out_csv <- args[[1]]
.libPaths(c(args[[2]], .libPaths()))
cases <- if (length(args) >= 3 && nzchar(args[[3]])) strsplit(args[[3]], ",")[[1]] else
  c("scatter_pch1", "heatmap", "text", "ggplot_point", "matplot", "ggplot_line")
max_n <- if (length(args) >= 4) as.numeric(args[[4]]) else Inf
script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
source(file.path(script_dir, "..", "cases.R"))
suppressPackageStartupMessages(library(unigd))
P <- function(name) get(name, envir = asNamespace("unigd"))

k <- 20
rows <- list()
for (case in cases) {
  for (n in case_sizes(case)) {
    if (n > max_n) next
    pc <- make_case(case, n)
    ugd(width = 720, height = 576)
    pc$draw()
    dev.off()
    b0 <- P("perf_heap_bytes_")()
    ugd(width = 720, height = 576)
    pc$draw()
    page_bytes <- P("perf_heap_bytes_")() - b0
    dn <- dev.cur()
    s <- P("perf_snapshot_")(dn, 15)
    snap <- P("perf_snapshot_hold_")(dn, k) / k
    P("perf_snapshot_release_")()
    dev.off()
    rows[[length(rows) + 1]] <- data.frame(
      case = case, n = n, draw_calls = s[["draw_calls"]], page_bytes = page_bytes,
      median_s = s[["median_s"]], min_s = s[["min_s"]], snapshot_bytes = snap
    )
    message(sprintf("%-14s n=%-8g page %10.0f B (%6.1f B/dc)  clone %9.1f us  %10.0f B",
                    case, n, page_bytes, page_bytes / s[["draw_calls"]],
                    s[["median_s"]] * 1e6, snap))
  }
}
write.csv(do.call(rbind, rows), out_csv, row.names = FALSE)
