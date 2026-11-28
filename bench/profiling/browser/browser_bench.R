#!/usr/bin/env Rscript
# Browser-side cost of the SVG path vs client-side rendering, in headless
# Chrome via chromote.
#
# Usage: Rscript bench/profiling/browser/browser_bench.R <svg_dir> <out_dir> [lib] [max_n] [parts]
#   parts    comma list of svg,client (default both)
#   svg_dir  directory of SVG files named <case>_<n>_<variant>.svg (written by
#            probe/probe_run.R)
#
# Writes <out_dir>/browser.csv (kind,case,n,variant,rep,metric,value).

args <- commandArgs(trailingOnly = TRUE)
svg_dir <- normalizePath(args[[1]])
out_dir <- args[[2]]
if (length(args) >= 3 && nzchar(args[[3]])) .libPaths(c(args[[3]], .libPaths()))
max_n <- if (length(args) >= 4 && nzchar(args[[4]])) as.numeric(args[[4]]) else Inf
parts <- if (length(args) >= 5) strsplit(args[[5]], ",")[[1]] else c("svg", "client")
script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
suppressPackageStartupMessages({
  library(chromote)
  library(httpuv)
})

port <- httpuv::randomPort()
srv <- httpuv::startServer("127.0.0.1", port, list(
  call = function(req) list(status = 404L, headers = list(), body = ""),
  staticPaths = list(
    "/bench" = httpuv::staticPath(script_dir, indexhtml = FALSE),
    "/svg" = httpuv::staticPath(svg_dir, indexhtml = FALSE)
  )
))
on.exit(httpuv::stopServer(srv), add = TRUE)
base <- sprintf("http://127.0.0.1:%d", port)

# GPU stays enabled (chromote disables it by default) so WebGL uses the real
# adapter like a desktop browser would.
chromote::set_chrome_args(c("--force-color-profile=srgb", "--disable-extensions",
                            "--mute-audio", "--ignore-gpu-blocklist"))
new_session <- function() {
  b <- ChromoteSession$new(width = 1200, height = 1000)
  b$Page$navigate(paste0(base, "/bench/bench.html"), timeout_ = 60)
  Sys.sleep(1)
  b
}
b <- new_session()

evaljs <- function(expr) {
  r <- b$Runtime$evaluate(expr, awaitPromise = TRUE, returnByValue = TRUE,
                          timeout_ = 900)
  if (!is.null(r$exceptionDetails)) stop(r$exceptionDetails$exception$description)
  r$result$value
}

rows <- list()
put <- function(kind, case, n, variant, rep, v) {
  v <- v[vapply(v, function(x) is.numeric(x) || is.character(x), TRUE)]
  rows[[length(rows) + 1]] <<- data.frame(
    kind = kind, case = case, n = n, variant = variant, rep = rep,
    metric = names(v), value = vapply(v, as.character, ""))
}
out_csv <- file.path(out_dir, "browser.csv")
flush_rows <- function() {
  if (!length(rows)) return()
  df <- do.call(rbind, rows)
  write.table(df, out_csv, sep = ",", row.names = FALSE,
              append = file.exists(out_csv), col.names = !file.exists(out_csv))
  rows <<- list()
}

run <- function(kind, case, n, variant, expr, reps) {
  for (rep in seq_len(reps)) {
    v <- tryCatch(evaljs(expr), error = function(e) {
      message("  error: ", conditionMessage(e))
      b <<- tryCatch({ b$close(); new_session() }, error = function(e) new_session())
      list(error = conditionMessage(e))
    })
    put(kind, case, n, variant, rep, v)
    if (!is.null(v$error)) break
  }
  flush_rows()
}

files <- list.files(svg_dir, pattern = "\\.svg$")
meta <- do.call(rbind, lapply(files, function(f) {
  m <- regmatches(f, regexec("^(.*)_([0-9.e+]+)_([a-z]+)\\.svg$", f))[[1]]
  data.frame(file = f, case = m[2], n = as.numeric(m[3]), variant = m[4])
}))
meta <- meta[meta$n <= max_n & "svg" %in% parts, ]
meta <- meta[order(meta$n, meta$case, meta$variant), ]

for (i in seq_len(nrow(meta))) {
  m <- meta[i, ]
  url <- paste0(base, "/svg/", m$file)
  reps <- if (m$n >= 1e6) 2 else 3
  message(sprintf("%s n=%g %s", m$case, m$n, m$variant))
  run("svg_img", m$case, m$n, m$variant, sprintf("svgImg('%s')", url), reps)
  run("svg_dom", m$case, m$n, m$variant, sprintf("svgDom('%s')", url), reps)
}

for (n in c(1e4, 1e5, 1e6, 1e7)) {
  if (n > max_n || !"client" %in% parts) next
  message(sprintf("client n=%g", n))
  run("webgl", "synthetic", n, "instanced", sprintf("webgl(%d)", as.integer(n)), 3)
  run("canvas2d", "synthetic", n, "arc_stroke", sprintf("canvas2d(%d)", as.integer(n)),
      if (n >= 1e7) 1 else 3)
}
b$close()
message("done")
