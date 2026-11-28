#!/usr/bin/env Rscript
# Before/after table from stage_bench.R results of two builds.
#
# Usage: Rscript bench/profiling/compare.R <before_dirs> <after_dirs> [out.md]
#   before_dirs, after_dirs  comma lists of run_all.R output directories; the
#                            repetitions of all runs on one side are pooled
#
# Times are medians over all repetitions; the range of the per-run medians is
# shown in brackets when there is more than one run. Memory is the private
# memory growth of the first construction per draw call.

args <- commandArgs(trailingOnly = TRUE)
stopifnot(length(args) >= 2)
read_side <- function(dirs) {
  dirs <- strsplit(dirs, ",")[[1]]
  do.call(rbind, lapply(seq_along(dirs), function(i) {
    d <- read.csv(file.path(dirs[[i]], "stages.csv"), stringsAsFactors = FALSE)
    d$run <- i
    d
  }))
}
before <- read_side(args[[1]])
after <- read_side(args[[2]])

fmt_s <- function(x) ifelse(is.na(x), "", ifelse(x < 0.01, sprintf("%.2f ms", x * 1e3),
                     ifelse(x < 1, sprintf("%.0f ms", x * 1e3), sprintf("%.2f s", x))))
fmt_b <- function(x) ifelse(is.na(x), "", ifelse(x < 2^20, sprintf("%.0f KB", x / 2^10),
                     sprintf("%.1f MB", x / 2^20)))

timing <- function(d, case, n, stage, variant) {
  x <- d[d$case == case & d$n == n & d$stage == stage & d$variant == variant &
           !is.na(d$seconds), ]
  if (!nrow(x)) return(c(med = NA, lo = NA, hi = NA, bytes = NA))
  runs <- tapply(x$seconds, x$run, median)
  c(med = median(x$seconds), lo = min(runs), hi = max(runs),
    bytes = median(x$bytes, na.rm = TRUE))
}
# Private memory growth of the first construction, total or per draw call.
memory <- function(d, case, n, per_dc) {
  m <- d[d$case == case & d$n == n & d$stage == "memory", ]
  v <- vapply(unique(m$run), function(r) {
    mm <- m[m$run == r, ]
    delta <- mm$value[mm$variant == "private_delta"][1]
    if (per_dc) delta / mm$value[mm$variant == "draw_calls"][1] else delta
  }, 0)
  if (!length(v)) return(c(med = NA, lo = NA, hi = NA))
  c(med = median(v), lo = min(v), hi = max(v))
}
cell <- function(t, f = fmt_s) {
  if (is.na(t[["med"]])) return("")
  s <- f(t[["med"]])
  if (!is.na(t[["lo"]]) && t[["lo"]] != t[["hi"]]) s <- paste0(s, " [", f(t[["lo"]]), "-", f(t[["hi"]]), "]")
  s
}
change <- function(b, a) {
  if (is.na(b) || is.na(a) || b == 0) return("")
  sprintf("%+.0f%%", (a / b - 1) * 100)
}

keys <- unique(after[, c("case", "n")])
keys <- keys[order(match(keys$case, unique(after$case)), keys$n), ]
rows <- list()
add <- function(...) rows[[length(rows) + 1]] <<- data.frame(..., check.names = FALSE)
for (k in seq_len(nrow(keys))) {
  case <- keys$case[[k]]
  n <- keys$n[[k]]
  nn <- format(n, scientific = TRUE)
  b <- timing(before, case, n, "construct", "ugd")
  a <- timing(after, case, n, "construct", "ugd")
  add(case = case, n = nn, metric = "construct", before = cell(b), after = cell(a),
      change = change(b[["med"]], a[["med"]]))
  b <- memory(before, case, n, FALSE)
  a <- memory(after, case, n, FALSE)
  add(case = case, n = nn, metric = "memory", before = cell(b, fmt_b), after = cell(a, fmt_b),
      change = change(b[["med"]], a[["med"]]))
  b <- memory(before, case, n, TRUE)
  a <- memory(after, case, n, TRUE)
  f <- function(x) sprintf("%.0f B", x)
  add(case = case, n = nn, metric = "memory per draw call", before = cell(b, f),
      after = cell(a, f), change = change(b[["med"]], a[["med"]]))
  for (stage in c("render", "save")) {
    for (v in unique(after$variant[after$stage == stage])) {
      b <- timing(before, case, n, stage, v)
      a <- timing(after, case, n, stage, v)
      add(case = case, n = nn, metric = paste(stage, v), before = cell(b), after = cell(a),
          change = change(b[["med"]], a[["med"]]))
      if (!is.na(a[["bytes"]]) && !identical(b[["bytes"]], a[["bytes"]])) {
        add(case = case, n = nn, metric = paste(stage, v, "size"), before = fmt_b(b[["bytes"]]),
            after = fmt_b(a[["bytes"]]), change = change(b[["bytes"]], a[["bytes"]]))
      }
    }
  }
}
tab <- do.call(rbind, rows)
out <- c(paste("|", paste(names(tab), collapse = " | "), "|"),
         paste0("|", paste(rep("---", ncol(tab)), collapse = "|"), "|"),
         apply(tab, 1, function(r) paste("|", paste(r, collapse = " | "), "|")))
if (length(args) >= 3) writeLines(out, args[[3]])
cat(out, sep = "\n")
