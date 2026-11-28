#!/usr/bin/env Rscript
# Copy-on-write snapshot cost per case (needs a build with snapshot_probe.cpp,
# see build_probe.R).
#
# Usage: Rscript bench/profiling/probe/snapshot_run.R <out_csv> <probe_lib> [cases] [max_n]
#
# Writes case,n,draw_calls,median_s,min_s,bytes: the median and minimum time
# of a Page::clone() of the drawn page, and the private memory one clone
# holds (the delta while 20 clones are alive, divided by 20).

args <- commandArgs(trailingOnly = TRUE)
out_csv <- args[[1]]
.libPaths(c(args[[2]], .libPaths()))
cases <- if (length(args) >= 3 && nzchar(args[[3]])) strsplit(args[[3]], ",")[[1]] else
  c("scatter_pch1", "heatmap")
max_n <- if (length(args) >= 4) as.numeric(args[[4]]) else Inf
script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
source(file.path(script_dir, "..", "cases.R"))
suppressPackageStartupMessages(library(unigd))
P <- function(name) get(name, envir = asNamespace("unigd"))

private_bytes <- function() {
  m <- ps::ps_memory_info()
  if ("mem_private" %in% names(m)) m[["mem_private"]] else m[["data"]]
}

k <- 20
rows <- list()
for (case in cases) {
  for (n in case_sizes(case)) {
    if (n > max_n) next
    pc <- make_case(case, n)
    ugd(width = 720, height = 576)
    pc$draw()
    dn <- dev.cur()
    s <- P("perf_snapshot_")(dn, 15)
    invisible(gc())
    m0 <- private_bytes()
    P("perf_snapshot_hold_")(dn, k)
    m1 <- private_bytes()
    P("perf_snapshot_release_")()
    dev.off()
    rows[[length(rows) + 1]] <- data.frame(case = case, n = n, draw_calls = s[["draw_calls"]],
                                           median_s = s[["median_s"]], min_s = s[["min_s"]],
                                           bytes = (m1 - m0) / k)
    message(sprintf("%-14s n=%-8g clone %9.1f us  %10.0f B", case, n,
                    s[["median_s"]] * 1e6, (m1 - m0) / k))
  }
}
write.csv(do.call(rbind, rows), out_csv, row.names = FALSE)
