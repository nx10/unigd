#!/usr/bin/env Rscript
# Draw-list study (P5), step 2: build the standalone bench with R's C++
# compiler and run every variant on every dump, one process per (dump,
# variant) so the memory numbers of one variant do not include another's.
#
# Usage: Rscript bench/profiling/p5/run_p5.R <dump_dir> <out_dir> [variants] [reps]
#   Writes <out_dir>/p5.csv (case,n,variant,rep,metric,value) and sysinfo.txt.
#   Dumps come from capture.R. reps defaults to 5 (3 above 2e6 primitives).

args <- commandArgs(trailingOnly = TRUE)
dump_dir <- args[[1]]
out_dir <- args[[2]]
variants <- if (length(args) >= 3 && nzchar(args[[3]])) strsplit(args[[3]], ",")[[1]] else
  c("list", "batch", "stream", "stream_runs")
reps <- if (length(args) >= 4) as.integer(args[[4]]) else 5L
script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
src_dir <- normalizePath(file.path(script_dir, "..", "..", "..", "src"))
dir.create(out_dir, showWarnings = FALSE, recursive = TRUE)

rcmd <- file.path(R.home("bin"), "R")
cfg <- function(v) trimws(system2(rcmd, c("CMD", "config", v), stdout = TRUE))
exe <- file.path(out_dir, if (.Platform$OS.type == "windows") "p5_bench.exe" else "p5_bench")
cxx <- strsplit(cfg("CXX17"), " ")[[1]]
cmd <- c(cxx[-1], "-O2", "-std=c++17", paste0("-I", shQuote(src_dir)),
         shQuote(file.path(script_dir, c("p5_bench.cpp", "common.cpp"))),
         shQuote(file.path(src_dir, "draw_data.cpp")), "-o", shQuote(exe))
message(paste(c(cxx[[1]], cmd), collapse = " "))
if (system2(cxx[[1]], cmd) != 0) stop("compile failed")

dumps <- list.files(dump_dir, pattern = "\\.p5d$", full.names = TRUE)
out_csv <- file.path(out_dir, "p5.csv")
unlink(out_csv)
writeLines("case,n,variant,rep,metric,value", out_csv)
for (d in dumps) {
  m <- regmatches(basename(d), regexec("^(.*)_([^_]+)\\.p5d$", basename(d)))[[1]]
  case <- m[[2]]
  n <- format(as.numeric(m[[3]]), scientific = TRUE)
  k <- if (file.size(d) > 2e8) min(reps, 3L) else reps
  for (v in variants) {
    message(sprintf("[%s] %s n=%s %s", format(Sys.time(), "%H:%M:%S"), case, n, v))
    res <- system2(exe, c(shQuote(d), case, n, v, k), stdout = TRUE)
    if (!is.null(attr(res, "status"))) stop("bench failed: ", d, " ", v)
    cat(res, file = out_csv, sep = "\n", append = TRUE)
  }
}

info <- c(
  paste("R:", R.version.string),
  paste("compiler:", system2(cxx[[1]], "--version", stdout = TRUE)[[1]]),
  paste("cpu:", if (.Platform$OS.type == "windows")
    system("powershell -NoProfile -Command (Get-CimInstance Win32_Processor).Name", intern = TRUE)
  else grep("model name", readLines("/proc/cpuinfo"), value = TRUE)[[1]]),
  paste("time:", format(Sys.time()))
)
writeLines(info, file.path(out_dir, "sysinfo.txt"))
