#!/usr/bin/env Rscript
# Draw-list study (P5), step 3: tables from p5.csv (medians over reps).
#
# Usage: Rscript bench/profiling/p5/summarize_p5.R <out_dir> [title]
#   Writes <out_dir>/tables.md.

args <- commandArgs(trailingOnly = TRUE)
out_dir <- args[[1]]
title <- if (length(args) >= 2) args[[2]] else "Draw-list prototypes"
d <- read.csv(file.path(out_dir, "p5.csv"), stringsAsFactors = FALSE)
d$n <- as.numeric(d$n)

case_order <- c("scatter_pch1", "scatter_percol", "ggplot_group_interleaved",
                "ggplot_group_sorted", "text", "lines", "polylines_many", "heatmap",
                "heatmap_irregular", "heatmap_na", "ggplot_tile", "stats_heatmap")
variants <- c("list", "batch", "stream", "stream_runs")
vlab <- c(list = "list", batch = "batch", stream = "stream", stream_runs = "stream+runs")

med <- aggregate(value ~ case + n + variant + metric, d[d$rep > 0, ], median)
prims <- unique(d[d$metric == "prims", c("case", "n", "value")])
names(prims)[3] <- "prims"
keys <- unique(med[, c("case", "n")])
keys <- keys[order(match(keys$case, case_order), keys$n), ]

get <- function(cs, n, v, m) {
  x <- med$value[med$case == cs & med$n == n & med$variant == v & med$metric == m]
  if (length(x)) x[[1]] else NA_real_
}
np <- function(cs, n) prims$prims[prims$case == cs & prims$n == n][[1]]

fmt_n <- function(x) formatC(x, format = "g", digits = 3)
fmt_int <- function(x) ifelse(is.na(x), "", formatC(x, format = "d", big.mark = ","))
fmt_num <- function(x, digits = 1) ifelse(is.na(x), "", formatC(x, format = "f", digits = digits))
fmt_t <- function(s) {
  ifelse(is.na(s), "",
    ifelse(s < 1e-3, sprintf("%.0f us", s * 1e6),
      ifelse(s < 1, sprintf("%.1f ms", s * 1e3), sprintf("%.2f s", s))))
}
fmt_b <- function(b) {
  ifelse(is.na(b), "",
    ifelse(b < 1024, sprintf("%.0f B", b),
      ifelse(b < 1024^2, sprintf("%.0f KB", b / 1024),
        ifelse(b < 1024^3, sprintf("%.1f MB", b / 1024^2), sprintf("%.2f GB", b / 1024^3)))))
}

lines <- c(paste("#", title), "")
table <- function(heading, note, cols, rowfun, filter = function(cs, n) TRUE) {
  lines <<- c(lines, paste("##", heading), "")
  if (nzchar(note)) lines <<- c(lines, note, "")
  lines <<- c(lines, paste0("| ", paste(cols, collapse = " | "), " |"),
              paste0("|", paste(rep("---", length(cols)), collapse = "|"), "|"))
  for (i in seq_len(nrow(keys))) {
    cs <- keys$case[[i]]
    n <- keys$n[[i]]
    if (!filter(cs, n)) next
    lines <<- c(lines, paste0("| ", paste(rowfun(cs, n), collapse = " | "), " |"))
  }
  lines <<- c(lines, "")
}
per_variant <- function(f) function(cs, n) {
  c(cs, fmt_n(n), fmt_int(np(cs, n)), vapply(variants, function(v) f(cs, n, v), ""))
}
vcols <- function(extra = character()) c("case", "n", "prims", unname(vlab[variants]), extra)

table("Retained heap per primitive",
      "Bytes the page holds after the build (counted usable size of every heap block), divided by primitives.",
      vcols(), per_variant(function(cs, n, v) fmt_num(get(cs, n, v, "live_bytes") / np(cs, n))))

table("Peak heap during the build, per primitive",
      "Includes the device buffer (list) and vector growth.",
      vcols(), per_variant(function(cs, n, v) fmt_num(get(cs, n, v, "peak_bytes") / np(cs, n))))

table("Peak heap during the build, total", "",
      vcols(), per_variant(function(cs, n, v) fmt_b(get(cs, n, v, "peak_bytes"))))

table("Heap blocks per primitive", "",
      vcols(), per_variant(function(cs, n, v) fmt_num(get(cs, n, v, "live_allocs") / np(cs, n), 3)))

table("Append time per primitive (ns)",
      "Replaying the captured device callbacks into an empty page, including clip changes and the final flush.",
      vcols(), per_variant(function(cs, n, v) fmt_num(get(cs, n, v, "append_s") / np(cs, n) * 1e9)))

table("No-op visit per primitive (ns)",
      "One pass reading the first coordinate of every primitive.",
      vcols(), per_variant(function(cs, n, v) fmt_num(get(cs, n, v, "visit_noop_s") / np(cs, n) * 1e9, 2)))

table("Full visit per primitive (ns)",
      "One pass that reconstructs every primitive's full style and geometry and hands it to the same out-of-line sink.",
      vcols(), per_variant(function(cs, n, v) fmt_num(get(cs, n, v, "visit_full_s") / np(cs, n) * 1e9, 2)))

table("Runs (same type, clip and full style)",
      "Run count is a property of the plot (identical for every variant, checked); the time is each variant's cost to produce the run list.",
      c("case", "n", "prims", "runs", "mean run", "longest", "in runs >= 64",
        paste(vlab[variants], "time")),
      function(cs, n) {
        r <- get(cs, n, "list", "runs")
        c(cs, fmt_n(n), fmt_int(np(cs, n)), fmt_int(r), fmt_num(np(cs, n) / r),
          fmt_int(get(cs, n, "list", "runs_longest")),
          sprintf("%.0f%%", 100 * get(cs, n, "list", "runs_prims_ge64") / np(cs, n)),
          vapply(variants, function(v) fmt_t(get(cs, n, v, "runs_s")), ""))
      })

table("Storage units",
      "list: draw calls; batch: batches (runs split at segment limits); stream: 64 KiB chunks.",
      vcols(), per_variant(function(cs, n, v) fmt_int(get(cs, n, v, "units"))))

table("Copy-on-write snapshot (Page::clone when a render holds the page)",
      "Time / newly allocated bytes. list copies one shared_ptr per primitive; batch and stream share sealed segments/chunks and copy only the open one.",
      vcols(), per_variant(function(cs, n, v)
        paste(fmt_t(get(cs, n, v, "cow_clone_s")), "/", fmt_b(get(cs, n, v, "cow_clone_bytes")))))

table("Full deep copy (no sharing)", "For comparison: what a snapshot costs without sealed sharing.",
      vcols(), per_variant(function(cs, n, v)
        if (v == "list") "" else paste(fmt_t(get(cs, n, v, "deep_clone_s")), "/",
                                       fmt_b(get(cs, n, v, "deep_clone_bytes")))))

table("Destroying the page", "", vcols(),
      per_variant(function(cs, n, v) fmt_t(get(cs, n, v, "destroy_s"))))

table("P5b: heatmap lattices",
      "Candidates: runs of >= 4 consecutive borderless rects with the same clip and line style (fill may differ). Lattice: sizes and positions agree within 1e-6 px and no cell repeats. Exact: every w and h bit-identical.",
      c("case", "n", "rects in candidates", "in lattices", "full lattices", "size bit-exact",
        "largest grid", "max size dev (px)", "max pos dev (px)",
        paste(vlab[variants], "detect")),
      function(cs, n) {
        g <- function(m) get(cs, n, "list", m)
        c(cs, fmt_n(n), fmt_int(g("lattice_cand_rects")), fmt_int(g("lattice_rects")),
          fmt_int(g("lattice_full_rects")), fmt_int(g("lattice_size_exact_rects")),
          if (g("lattice_nx") > 0) sprintf("%d x %d (%.0f%% filled)", g("lattice_nx"),
                                           g("lattice_ny"), 100 * g("lattice_fill_frac")) else "",
          sprintf("%.1e", g("lattice_max_size_dev")), sprintf("%.1e", g("lattice_max_pos_dev")),
          vapply(variants, function(v) fmt_t(get(cs, n, v, "lattice_s")), ""))
      },
      filter = function(cs, n) get(cs, n, "list", "lattice_candidates") > 0)

# Correctness: every variant must hand the sink the same primitives.
chk <- med[med$metric %in% c("full_checksum_lo", "full_prims", "runs"), ]
bad <- aggregate(value ~ case + n + metric, chk, function(x) length(unique(x)))
bad <- bad[bad$value > 1, ]
lines <- c(lines, "## Cross-variant check", "",
           if (nrow(bad) == 0) "Full-visit checksums, primitive counts and run counts agree for every variant and case." else
             paste("MISMATCH:", paste(bad$case, bad$n, bad$metric, collapse = "; ")), "")

writeLines(lines, file.path(out_dir, "tables.md"))
message("wrote ", file.path(out_dir, "tables.md"))
