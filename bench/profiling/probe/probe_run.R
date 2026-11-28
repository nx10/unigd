#!/usr/bin/env Rscript
# Run the C++ probes (needs the instrumented build from build_probe.R).
#
# Usage: Rscript bench/profiling/probe/probe_run.R <out_dir> <probe_lib> [cases] [max_n] [min_n]
#
# Writes <out_dir>/probe.csv (case,n,probe,metric,rep,value) and, for scatter
# cases up to 1e6, SVG variant files under <out_dir>/svg/ for the browser bench.

args <- commandArgs(trailingOnly = TRUE)
out_dir <- args[[1]]
.libPaths(c(args[[2]], .libPaths()))
script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
source(file.path(script_dir, "..", "cases.R"))
cases <- if (length(args) >= 3 && nzchar(args[[3]])) strsplit(args[[3]], ",")[[1]] else CASES
max_n <- if (length(args) >= 4) as.numeric(args[[4]]) else Inf
min_n <- if (length(args) >= 5) as.numeric(args[[5]]) else 0
suppressPackageStartupMessages(library(unigd))
stopifnot(exists("perf_sizeof_", envir = asNamespace("unigd")))
P <- function(name) get(name, envir = asNamespace("unigd"))

dir.create(file.path(out_dir, "svg"), showWarnings = FALSE, recursive = TRUE)
out_csv <- file.path(out_dir, "probe.csv")
rows <- list()
put <- function(case, n, probe, v, rep = 1) {
  rows[[length(rows) + 1]] <<- data.frame(case = case, n = n, probe = probe,
                                          metric = names(v), rep = rep,
                                          value = unname(v))
}
flush_rows <- function() {
  df <- do.call(rbind, rows)
  write.table(df, out_csv, sep = ",", row.names = FALSE,
              append = file.exists(out_csv), col.names = !file.exists(out_csv))
  rows <<- list()
}

if (min_n == 0) {
  put("none", NA, "sizeof", P("perf_sizeof_")())
  for (n in c(1e5, 1e6, 1e7)) {
    for (rep in 1:3) put("synthetic_circles", n, "alloc", P("perf_alloc_")(n), rep)
  }
  flush_rows()
  message("sizeof/alloc done")
}

reps_for <- function(n) if (n >= 1e7) 1 else 3

for (case in cases) {
  for (n in case_sizes(case)) {
    if (n > max_n || n < min_n) next
    message(sprintf("%s n=%g", case, n))
    pc <- make_case(case, n)
    ugd(width = 720, height = 576)
    pc$draw()
    dn <- dev.cur()
    k <- reps_for(n)
    for (r in c("svg", "svgz", "json", "png", "pdf")) {
      if (n >= 1e7 && r == "pdf") next
      for (rep in seq_len(k)) {
        invisible(gc())
        put(case, n, paste0("render_split:", r), P("perf_render_split_")(dn, r), rep)
      }
    }
    for (rep in seq_len(k)) put(case, n, "visit", P("perf_visit_")(dn), rep)
    write_svg <- grepl("^scatter|^ggplot", case) && n <= 1e6
    for (rep in seq_len(k)) {
      prefix <- if (write_svg && rep == 1)
        file.path(out_dir, "svg", sprintf("%s_%g", case, n)) else ""
      v <- P("perf_svg_variants_")(dn, prefix)
      for (nm in names(v)) put(case, n, paste0("svg_variant:", nm), v[[nm]], rep)
    }
    # The "batched" Cairo variant is superlinear (about 120 s at 1e6 open
    # circles), so the raster variants stop at 1e6.
    if (n < 1e7) for (rep in seq_len(k)) {
      prefix <- if (rep == 1 && n == 1e6)
        file.path(out_dir, sprintf("cairo_%s_%g", case, n)) else ""
      put(case, n, "cairo_variants", P("perf_cairo_variants_")(dn, prefix), rep)
    }
    if (case == "text") {
      lab <- paste0("L", seq_len(n))
      for (rep in seq_len(k)) put(case, n, "strwidth", P("perf_strwidth_")(dn, lab, 0.7), rep)
    }
    dev.off()
    flush_rows()
  }
}
message("done")
