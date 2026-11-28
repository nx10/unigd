#!/usr/bin/env Rscript
# Per-case worker for the unigd profiling study. Runs in a fresh process so the
# memory deltas are clean.
#
# Usage: Rscript stage_bench.R <case> <n> <out.csv> [lib] [stages]
#   lib     optional library path prepended to .libPaths() (unigd under test)
#   stages  comma list out of: engine,construct,render,replay,save,compare
#           (default: all)
#
# Environment: UNIGD_BENCH_RENDERERS, comma list of renderers for the render
# and save stages (default: svg,svgz,png,pdf,json; pdf is skipped at 1e7).
#
# Output: long-format CSV with columns
#   case,n,stage,variant,rep,seconds,bytes,value,unit

args <- commandArgs(trailingOnly = TRUE)
stopifnot(length(args) >= 3)
case <- args[[1]]
n <- as.numeric(args[[2]])
out_csv <- args[[3]]
if (length(args) >= 4 && nzchar(args[[4]])) .libPaths(c(args[[4]], .libPaths()))
stages <- if (length(args) >= 5) strsplit(args[[5]], ",")[[1]] else
  c("engine", "construct", "render", "replay", "save", "compare")

script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
source(file.path(script_dir, "cases.R"))

suppressPackageStartupMessages({
  library(unigd)
  library(devoid)
})

W <- 720
H <- 576
# PDF (Cairo and grDevices) is linear and ~27 s per 1e6 circles here, so it is
# skipped at 1e7 to keep the run time sane.
skip_pdf <- n >= 1e7
RENDERERS <- strsplit(Sys.getenv("UNIGD_BENCH_RENDERERS", "svg,svgz,png,pdf,json"), ",")[[1]]
if (skip_pdf) RENDERERS <- setdiff(RENDERERS, "pdf")

rows <- list()
emit <- function(stage, variant, rep = NA, seconds = NA, bytes = NA,
                 value = NA, unit = NA) {
  rows[[length(rows) + 1]] <<- data.frame(
    case = case, n = n, stage = stage, variant = variant, rep = rep,
    seconds = seconds, bytes = bytes, value = value, unit = unit,
    stringsAsFactors = FALSE
  )
}
flush_rows <- function() {
  if (!length(rows)) return(invisible())
  df <- do.call(rbind, rows)
  write.table(df, out_csv, sep = ",", row.names = FALSE, append = file.exists(out_csv),
              col.names = !file.exists(out_csv))
  rows <<- list()
}

now <- function() as.numeric(bench::hires_time())

# Adaptive repetition: more reps for fast runs, fewer for very slow ones.
n_reps <- function(first_s) {
  if (first_s < 0.5) 9 else if (first_s < 3) 5 else if (first_s < 20) 3 else
    if (first_s < 30) 2 else 1
}

# `run` performs one measured repetition and returns list(s = seconds,
# bytes = output size or NA). Optional `prep` runs untimed before each rep.
measure <- function(stage, variant, run, prep = NULL) {
  one <- function() {
    if (!is.null(prep)) prep()
    invisible(gc(verbose = FALSE))
    run()
  }
  r1 <- tryCatch(one(), error = function(e) {
    message(sprintf("  [%s/%s] error: %s", stage, variant, conditionMessage(e)))
    NULL
  })
  if (is.null(r1)) {
    emit(stage, variant, rep = 1, value = NA, unit = "error")
    return(invisible(NULL))
  }
  res <- list(r1)
  k <- n_reps(r1$s)
  if (k > 1) for (i in 2:k) res[[i]] <- one()
  for (i in seq_along(res)) {
    emit(stage, variant, rep = i, seconds = res[[i]]$s,
         bytes = if (is.null(res[[i]]$bytes)) NA else res[[i]]$bytes)
  }
  med <- median(vapply(res, function(r) r$s, 0))
  message(sprintf("  %-10s %-16s median %8.3f s  (%d reps)", stage, variant, med,
                  length(res)))
  flush_rows()
  invisible(med)
}

mem_private <- function() ps::ps_memory_info()[["mem_private"]]
r_heap_bytes <- function() {
  g <- gc(verbose = FALSE)
  # Ncells are 56 bytes on 64-bit, Vcells 8 bytes
  g["Ncells", "used"] * 56 + g["Vcells", "used"] * 8
}

out_bytes <- function(x) {
  if (is.character(x)) sum(nchar(x, type = "bytes")) else length(x)
}

pc <- make_case(case, n)
draw <- pc$draw
emit("setup", "data+prebuild", seconds = pc$setup_s)
message(sprintf("== %s n=%g (setup %.2f s)", case, n, pc$setup_s))

# ---- 1. Engine baseline ---------------------------------------------------
if ("engine" %in% stages) {
  measure("engine", "void_dev", function() {
    t0 <- now(); void_dev(); draw(); dev.off(); list(s = now() - t0)
  })
  measure("engine", "void_dev+dl", function() {
    t0 <- now(); void_dev(); dev.control("enable"); draw(); dev.off()
    list(s = now() - t0)
  })
  measure("engine", "pdf_null", function() {
    t0 <- now(); pdf(NULL, width = W / 72, height = H / 72); draw(); dev.off()
    list(s = now() - t0)
  })
  fo <- make_frame_only(case, n)
  if (!is.null(fo)) {
    measure("engine", "void_frame_only", function() {
      t0 <- now(); void_dev(); fo(); dev.off(); list(s = now() - t0)
    })
  }
}

# ---- 2. Draw-list construction (+ memory) ----------------------------------
if (any(c("construct", "render", "replay", "save") %in% stages)) {
  invisible(gc(verbose = FALSE))
  m0 <- mem_private()
  h0 <- r_heap_bytes()
  t0 <- now()
  ugd(width = W, height = H)
  draw()
  t_first <- now() - t0
  invisible(gc(verbose = FALSE))
  m1 <- mem_private()
  h1 <- r_heap_bytes()
  meta <- ugd_render(as = "meta")
  # keys are quoted since the meta renderer writes valid JSON
  n_dc <- as.numeric(sub('.*draw_calls"?: *([0-9]+).*', "\\1", meta))
  n_clip <- as.numeric(sub('.*clips"?: *([0-9]+).*', "\\1", meta))
  emit("construct", "ugd_first", rep = 1, seconds = t_first)
  emit("memory", "draw_calls", value = n_dc, unit = "count")
  emit("memory", "clips", value = n_clip, unit = "count")
  emit("memory", "private_delta", value = m1 - m0, unit = "bytes")
  emit("memory", "r_heap_delta", value = h1 - h0, unit = "bytes")
  emit("memory", "peak_private", value = ps::ps_memory_info()[["peak_pagefile"]],
       unit = "bytes")
  message(sprintf("  draw calls %g, private delta %.1f MB (%.1f B/dc), R heap delta %.1f MB",
                  n_dc, (m1 - m0) / 2^20, (m1 - m0) / n_dc, (h1 - h0) / 2^20))
  flush_rows()

  # ---- 3. Rendering per renderer (page already constructed) ---------------
  if ("render" %in% stages) {
    for (r in RENDERERS) {
      measure("render", r, function() {
        t0 <- now()
        x <- ugd_render(as = r)
        s <- now() - t0
        list(s = s, bytes = out_bytes(x))
      })
    }
  }

  # Replay at a different size forces the graphics engine to re-run the
  # display list (what httpgd does on every browser resize).
  if ("replay" %in% stages) {
    flip <- FALSE
    measure("replay", "resize+svg", function() {
      flip <<- !flip
      w <- if (flip) 800 else W
      h <- if (flip) 640 else H
      t0 <- now()
      x <- ugd_render(width = w, height = h, as = "svg")
      list(s = now() - t0, bytes = out_bytes(x))
    })
  }

  # ugd_save() of the existing page, file size in bytes.
  if ("save" %in% stages) {
    for (r in RENDERERS) {
      f <- tempfile(fileext = paste0(".", r))
      measure("save", r, function() {
        t0 <- now()
        ugd_save(f, as = r)
        list(s = now() - t0, bytes = file.size(f))
      })
      unlink(f)
    }
  }

  t0 <- now()
  dev.off()
  emit("destroy", "dev.off", rep = 1, seconds = now() - t0)

  if ("construct" %in% stages) {
    destroy_s <- c()
    measure("construct", "ugd", function() {
      t0 <- now(); ugd(width = W, height = H); draw(); s <- now() - t0
      t1 <- now(); dev.off(); destroy_s <<- c(destroy_s, now() - t1)
      list(s = s)
    })
    for (i in seq_along(destroy_s)) {
      emit("destroy", "dev.off", rep = i + 1, seconds = destroy_s[[i]])
    }
    flush_rows()
  }
}

# ---- 5. End-to-end comparison with other devices ---------------------------
if ("compare" %in% stages) {
  tf <- function(ext) tempfile(fileext = ext)
  file_dev <- function(variant, open, ext) {
    measure("e2e", variant, function() {
      f <- tf(ext)
      on.exit(unlink(f))
      t0 <- now(); open(f); draw(); dev.off(); s <- now() - t0
      list(s = s, bytes = file.size(f))
    })
  }
  file_dev("ragg::agg_png", function(f) ragg::agg_png(f, W, H), ".png")
  file_dev("grDevices::png(cairo)",
           function(f) grDevices::png(f, W, H, type = "cairo"), ".png")
  file_dev("svglite", function(f) svglite::svglite(f, W / 72, H / 72), ".svg")
  if (!skip_pdf) {
    file_dev("grDevices::pdf", function(f) grDevices::pdf(f, W / 72, H / 72), ".pdf")
  }
  for (r in c("svg", "png")) {
    measure("e2e", paste0("unigd ", r), function() {
      f <- tf(paste0(".", r))
      on.exit(unlink(f))
      t0 <- now()
      ugd(width = W, height = H); draw(); ugd_save(f, as = r); dev.off()
      list(s = now() - t0, bytes = file.size(f))
    })
  }
}

flush_rows()
message("done")
