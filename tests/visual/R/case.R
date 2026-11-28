# One case: render, rasterize, compare. Everything a worker needs comes in
# `cfg` (see run.R), so this runs the same in the main process and in
# worker processes.

cairo_ids <- c("png", "png-base64", "tiff", "pdf", "ps", "eps")
svg_ids <- c("svg", "svgp", "svgz", "svgzp")

# The one size mismatch with a known cause: both dimensions scaled by
# 72 / 72.27, give or take a pixel of rounding.
tikz_units_bug <- "TikZ uses TeX points (1/72.27 in), not 1/72 in"
tikz_units_size <- function(v) {
  abs(v$out_w - v$ref_w * 72 / 72.27) <= 1 && abs(v$out_h - v$ref_h * 72 / 72.27) <= 1
}

# Severity used for baselines: a higher rank is worse.
status_rank <- c(ok = 0, minor = 1, warn = 1, unsupported = 1, diff = 2, fail = 2,
                 size = 2, error = 3, skipped = 3, missing = 3)

via_missing <- function(via, tools) {
  switch(via,
    rsvg = if (!tools$rsvg) "rsvg package not installed",
    chrome = if (!tools$chrome) "chromote/Chrome not available",
    tiff = if (!requireNamespace("tiff", quietly = TRUE)) "tiff package not installed",
    pdf = if (!nzchar(tools$gs) && !requireNamespace("pdftools", quietly = TRUE)) {
      "neither Ghostscript nor pdftools available"
    },
    gs = , eps = if (!nzchar(tools$gs)) "Ghostscript not found",
    latex = if (!nzchar(tools$latex)) {
      "no LaTeX engine found"
    } else if (!nzchar(tools$gs)) {
      "Ghostscript not found"
    },
    NULL
  )
}

known_bug <- function(case, col) {
  hits <- character()
  for (k in names(case$known)) {
    if (k == col$id || k == col$renderer ||
        (k == "cairo" && col$renderer %in% cairo_ids) ||
        (k == "svg*" && col$renderer %in% svg_ids)) {
      hits <- c(hits, case$known[[k]])
    }
  }
  paste(unique(hits), collapse = "; ")
}

add_known <- function(known, extra) {
  k <- unique(c(strsplit(known, "; ")[[1]], extra))
  paste(k[nzchar(k)], collapse = "; ")
}

# Score based status, ignoring the image size.
content_status <- function(case, cmp, cfg) {
  bad <- cmp$score > cfg$tol_ok || cmp$blob > 0 || cmp$sharp > sharp_min(cfg$scale)
  if (case$expect == "unsupported") return(if (bad) "unsupported" else "ok")
  if (!bad) "ok" else if (cmp$score <= cfg$tol_minor) "minor" else "diff"
}

# Headless Chrome session of this process, started on first use.
.chrome <- new.env()
get_chrome <- function() {
  if (is.null(.chrome$b)) .chrome$b <- chrome_new()
  .chrome$b
}
close_chrome <- function() {
  if (!is.null(.chrome$b)) invisible(try(.chrome$b$close(), silent = TRUE))
  .chrome$b <- NULL
}

rasterize <- function(col, f, out, case, cfg) {
  w <- case$width
  h <- case$height
  s <- cfg$scale
  switch(col$via,
    rsvg = rasterize_rsvg(f, out, w * s, h * s),
    chrome = rasterize_chrome(get_chrome(), f, out, w, h, s),
    copy = rasterize_passthrough(f, out),
    base64 = rasterize_base64(f, out),
    tiff = rasterize_tiff(f, out),
    pdf = rasterize_pdf(f, out, 72 * s, cfg$tools),
    gs = , eps = run_gs(cfg$tools$gs, f, out, 72 * s, media = c(w, h)),
    latex = rasterize_tikz(f, out, w, h, 72 * s, cfg$tools),
    replay = replay_json(f, out, s)
  )
}

rel <- function(f) if (is.na(f)) NA_character_ else file.path(basename(dirname(f)), basename(f))

join <- function(x) paste(x[nzchar(x)], collapse = "; ")

new_row <- function(case, col, page) {
  list(case = case$name, group = case$group, page = page, column = col$id,
       renderer = col$renderer, expect = case$expect, known = known_bug(case, col),
       caveat = col$caveat %||% "", status = NA_character_, content = NA_character_,
       score = NA_real_, bad_px = NA_real_, mean = NA_real_, blob = NA_real_,
       sharp = NA_real_, note = "", warnings = "", case_warnings = "",
       reference = NA_character_, output = NA_character_, diff = NA_character_,
       raw = NA_character_)
}

# Rows for a case that could not run at all.
error_rows <- function(case, cfg, msg) {
  rows <- lapply(cfg$columns, function(col) {
    r <- new_row(case, col, 1L)
    r$status <- r$content <- "error"
    r$note <- msg
    as.data.frame(r, stringsAsFactors = FALSE)
  })
  do.call(rbind, rows)
}

run_case <- function(case, cfg) {
  t0 <- Sys.time()
  avail <- vapply(cfg$columns, function(c) c$renderer %in% cfg$available, TRUE)
  renderers <- unique(vapply(cfg$columns[avail], `[[`, "", "renderer"))
  ref <- render_reference(case, cfg$img_dir, cfg$scale)
  ug <- render_unigd(case, renderers, cfg$raw_dir, cfg$scale)
  n_pages <- max(1L, length(ref$files), ug$pages)
  case_warn <- join(c(
    if (length(ref$warnings)) paste("reference:", ref$warnings),
    if (length(ug$warnings)) paste("unigd:", ug$warnings)
  ))
  rows <- list()
  for (p in seq_len(n_pages)) {
    ref_file <- if (p <= length(ref$files)) ref$files[p] else NA_character_
    for (col in cfg$columns) {
      row <- new_row(case, col, p)
      row$reference <- rel(ref_file)
      row$case_warnings <- case_warn
      o <- ug$outputs[ug$outputs$renderer == col$renderer & ug$outputs$page == p, ]
      miss <- via_missing(col$via, cfg$tools)
      if (!col$renderer %in% cfg$available) {
        row$status <- "error"
        row$note <- "renderer not registered"
      } else if (!nrow(o)) {
        row$status <- "error"
        row$note <- sprintf("page missing (unigd produced %d, reference %d)",
                            ug$pages, length(ref$files))
      } else if (!is.na(o$error)) {
        row$status <- "error"
        row$note <- paste("render failed:", first_line(o$error))
      } else if (!is.null(miss)) {
        row$status <- "skipped"
        row$note <- miss
        row$raw <- rel(o$file)
      } else if (startsWith(col$via, "check_")) {
        row$raw <- rel(o$file)
        chk <- capture(switch(col$via,
          check_json = check_json(o$file, expected_strings(case, p)),
          check_meta = check_meta(o$file, {
            j <- ug$outputs$file[ug$outputs$renderer == "json" & ug$outputs$page == p]
            if (length(j)) j else NA_character_
          }),
          check_strings = check_strings(o$file, expected_strings(case, p))
        ))
        if (!is.null(chk$error)) {
          row$status <- "error"
          row$note <- paste("check failed:", first_line(chk$error))
        } else {
          row$status <- chk$value$status
          row$note <- chk$value$note
          row$known <- add_known(row$known, chk$value$known %||% "")
        }
        row$warnings <- join(chk$warnings)
      } else if (is.na(ref_file) || !is.null(ref$error)) {
        row$status <- "error"
        row$note <- if (is.null(ref$error)) "reference has no such page" else {
          paste("case failed on the reference device:", first_line(ref$error))
        }
      } else {
        row$raw <- rel(o$file)
        out_png <- page_file(cfg$img_dir, case$name, col$id, p, ".png")
        diff_png <- page_file(cfg$img_dir, case$name, paste0(col$id, "-diff"), p, ".png")
        r <- capture(rasterize(col, o$file, out_png, case, cfg))
        cmp <- if (is.null(r$error)) {
          capture(compare_images(ref_file, out_png, diff_png, cfg$scale,
                                 flatten = isTRUE(col$opaque)))
        }
        if (!is.null(r$error)) {
          row$status <- "error"
          row$note <- paste("rasterize failed:", first_line(r$error))
          # a broken or timed out Chrome session is replaced on next use
          if (col$via == "chrome") close_chrome()
        } else if (!is.null(cmp$error)) {
          row$status <- "error"
          row$note <- paste("compare failed:", first_line(cmp$error))
        } else {
          v <- cmp$value
          row[c("score", "bad_px", "mean", "blob", "sharp")] <-
            v[c("score", "bad_px", "mean", "blob", "sharp")]
          row$content <- content_status(case, v, cfg)
          row$status <- if (v$size_ok) row$content else "size"
          if (!v$size_ok && col$renderer == "tikz" && tikz_units_size(v)) {
            row$known <- add_known(row$known, tikz_units_bug)
          }
          row$note <- join(c(r$value$note, v$note))
          row$output <- rel(out_png)
          row$diff <- rel(diff_png)
        }
        row$warnings <- join(c(r$warnings, cmp$warnings))
      }
      if (nrow(o)) row$warnings <- join(unique(c(o$warnings, row$warnings)))
      if (is.na(row$content)) row$content <- row$status
      if (!is.null(ug$error)) {
        row$note <- join(c(row$note, paste("draw error on unigd:", first_line(ug$error))))
      }
      rows[[length(rows) + 1]] <- as.data.frame(row, stringsAsFactors = FALSE)
    }
  }
  message(sprintf("  %-24s %d page(s) %5.1fs", case$name, n_pages,
                  as.numeric(Sys.time() - t0, units = "secs")))
  do.call(rbind, rows)
}

# Never fails: errors become error rows.
run_case_safe <- function(case, cfg) {
  r <- capture(run_case(case, cfg))
  rows <- if (is.null(r$error)) r$value else {
    error_rows(case, cfg, paste("case crashed:", first_line(r$error)))
  }
  # warnings outside the captured steps belong to the case
  if (length(r$warnings)) {
    rows$case_warnings <- vapply(rows$case_warnings, function(w) {
      join(c(w, paste("harness:", r$warnings)))
    }, "", USE.NAMES = FALSE)
  }
  rows
}
