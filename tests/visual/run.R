#!/usr/bin/env Rscript
# unigd visual regression suite.
#
# Renders every case in cases.R with a trusted reference device (ragg) and
# with every available unigd renderer, rasterizes vector output, diffs the
# images and writes an HTML report. See README.md.
#
# Usage: Rscript tests/visual/run.R [options]
#   --out=DIR           report directory (default tests/visual/_report)
#   --cases=REGEX       only cases whose name matches
#   --renderers=a,b     only these renderer ids
#   --scale=N           pixel scale (default 2)
#   --update-baseline   write current scores as this platform's baseline
#   --strict            exit non-zero on regressions against the baseline
#   --no-chrome         skip headless Chrome rasterization
#   --jobs=N            cases rendered in parallel (default: cores, max 8)

local({
  args <- commandArgs(trailingOnly = FALSE)
  f <- sub("^--file=", "", grep("^--file=", args, value = TRUE))
  here <- if (length(f)) dirname(normalizePath(f)) else file.path("tests", "visual")
  assign("visual_dir", here, envir = globalenv())
})

opt <- function(name, default = NULL) {
  a <- commandArgs(trailingOnly = TRUE)
  hit <- grep(paste0("^--", name, "(=|$)"), a, value = TRUE)
  if (!length(hit)) return(default)
  v <- sub(paste0("^--", name, "=?"), "", hit[1])
  if (nzchar(v)) v else TRUE
}

for (f in list.files(file.path(visual_dir, "R"), "\\.R$", full.names = TRUE)) {
  source(f)
}
source(file.path(visual_dir, "cases.R"))

suppressPackageStartupMessages({
  library(unigd)
  library(graphics)
  library(grDevices)
})
for (p in c("ragg", "png", "jsonlite")) {
  if (!requireNamespace(p, quietly = TRUE)) stop("package ", p, " is required")
}

out_dir <- opt("out", file.path(visual_dir, "_report"))
scale <- as.numeric(opt("scale", 2))
case_filter <- opt("cases", NULL)
renderer_filter <- opt("renderers", NULL)
update_baseline <- isTRUE(opt("update-baseline", FALSE))
strict <- isTRUE(opt("strict", FALSE))
if (isTRUE(opt("no-chrome", FALSE))) Sys.setenv(UNIGD_VISUAL_NO_CHROME = "true")
jobs <- as.integer(opt("jobs", min(8L, parallel::detectCores(), na.rm = TRUE)))

# Score thresholds in percent of differing pixels.
tol_ok <- 0.5
tol_minor <- 2

img_dir <- file.path(out_dir, "img")
raw_dir <- file.path(out_dir, "raw")
dir.create(img_dir, recursive = TRUE, showWarnings = FALSE)
dir.create(raw_dir, recursive = TRUE, showWarnings = FALSE)
# absolute, since the TikZ rasterizer changes the working directory
out_dir <- normalizePath(out_dir)
img_dir <- normalizePath(img_dir)
raw_dir <- normalizePath(raw_dir)
unlink(list.files(img_dir, full.names = TRUE))
unlink(list.files(raw_dir, full.names = TRUE))

tools <- tools_available()
available <- unigd::ugd_renderers()$id

# Report columns: a renderer plus the way its output is checked.
columns <- list(
  list(id = "svg", renderer = "svg", via = "rsvg"),
  list(id = "svg/chrome", renderer = "svg", via = "chrome"),
  list(id = "svgp", renderer = "svgp", via = "rsvg"),
  list(id = "svgp/chrome", renderer = "svgp", via = "chrome"),
  list(id = "svgz", renderer = "svgz", via = "rsvg"),
  list(id = "svgzp", renderer = "svgzp", via = "rsvg"),
  list(id = "png", renderer = "png", via = "copy"),
  list(id = "png-base64", renderer = "png-base64", via = "base64"),
  list(id = "tiff", renderer = "tiff", via = "tiff"),
  list(id = "pdf", renderer = "pdf", via = "pdf"),
  # PostScript has no alpha channel: compared over white
  list(id = "ps", renderer = "ps", via = "gs", opaque = TRUE),
  list(id = "eps", renderer = "eps", via = "eps", opaque = TRUE),
  list(id = "tikz", renderer = "tikz", via = "latex",
       caveat = "text is typeset by LaTeX, so text differs in shape and width"),
  list(id = "json/replay", renderer = "json", via = "replay"),
  list(id = "json", renderer = "json", via = "check_json"),
  list(id = "meta", renderer = "meta", via = "check_meta",
       known = "invalid JSON (unquoted keys)"),
  list(id = "strings", renderer = "strings", via = "check_strings")
)
columns <- Filter(function(c) c$renderer %in% available, columns)
if (!is.null(renderer_filter)) {
  keep <- strsplit(renderer_filter, ",")[[1]]
  columns <- Filter(function(c) c$renderer %in% keep, columns)
}

via_missing <- function(via) {
  switch(via,
    rsvg = if (!tools$rsvg) "rsvg package not installed",
    chrome = if (!tools$chrome) "chromote/Chrome not available",
    tiff = if (!requireNamespace("tiff", quietly = TRUE)) "tiff package not installed",
    pdf = if (!nzchar(tools$gs) && !requireNamespace("pdftools", quietly = TRUE)) {
      "neither Ghostscript nor pdftools available"
    },
    gs = , eps = if (!nzchar(tools$gs)) "Ghostscript not found",
    latex = if (!nzchar(tools$latex)) "no LaTeX engine found" else if (!nzchar(tools$gs)) "Ghostscript not found",
    NULL
  )
}

cases <- visual_cases
if (!is.null(case_filter)) cases <- cases[grepl(case_filter, names(cases))]

cairo_ids <- c("png", "png-base64", "tiff", "pdf", "ps", "eps")
svg_ids <- c("svg", "svgp", "svgz", "svgzp")

known_bug <- function(case, col) {
  hits <- col$known %||% character()
  for (k in names(case$known)) {
    if (k == col$id || k == col$renderer ||
        (k == "cairo" && col$renderer %in% cairo_ids) ||
        (k == "svg*" && col$renderer %in% svg_ids)) {
      hits <- c(hits, case$known[[k]])
    }
  }
  paste(unique(hits), collapse = "; ")
}

platform <- tolower(Sys.info()[["sysname"]])
baseline_file <- file.path(visual_dir, "baselines", paste0(platform, ".csv"))
baseline <- if (file.exists(baseline_file)) {
  utils::read.csv(baseline_file, stringsAsFactors = FALSE)
} else {
  NULL
}
baseline_score <- function(case, col, page) {
  if (is.null(baseline)) return(NA_real_)
  i <- which(baseline$case == case & baseline$column == col & baseline$page == page)
  if (length(i)) baseline$score[i[1]] else NA_real_
}

chrome <- NULL
get_chrome <- function() {
  if (is.null(chrome)) chrome <<- chrome_new()
  chrome
}

pixel_status <- function(case, score, blob) {
  bad <- score > tol_ok || blob > 0
  if (case$expect == "unsupported") return(if (bad) "unsupported" else "ok")
  if (!bad) "ok" else if (score <= tol_minor) "minor" else "diff"
}

rasterize <- function(col, f, out, case) {
  w <- case$width
  h <- case$height
  switch(col$via,
    rsvg = rasterize_rsvg(f, out, w * scale, h * scale),
    chrome = rasterize_chrome(get_chrome(), f, out, w, h, scale),
    copy = rasterize_passthrough(f, out),
    base64 = rasterize_base64(f, out),
    tiff = rasterize_tiff(f, out),
    pdf = rasterize_pdf(f, out, 72 * scale, tools),
    gs = , eps = run_gs(tools$gs, f, out, 72 * scale, media = c(w, h)),
    latex = rasterize_tikz(f, out, w, h, 72 * scale, tools),
    replay = replay_json(f, out, scale)
  )
}

rel <- function(f) if (is.na(f)) NA_character_ else file.path(basename(dirname(f)), basename(f))

# Render, rasterize and compare one case; returns its result rows.
run_case <- function(case) {
  results <- list()
  add_row <- function(...) {
    results[[length(results) + 1]] <<- data.frame(..., stringsAsFactors = FALSE)
  }
  t0 <- Sys.time()
  ref <- render_reference(case, img_dir, scale)
  ug <- render_unigd(case, unique(vapply(columns, `[[`, "", "renderer")), raw_dir, scale)
  n_pages <- max(length(ref$files), ug$pages)
  if (!is.null(ref$error)) message("  reference error in ", case$name, ": ", ref$error)
  if (!is.null(ug$error)) message("  unigd error in ", case$name, ": ", ug$error)
  for (p in seq_len(n_pages)) {
    ref_file <- if (p <= length(ref$files)) ref$files[p] else NA_character_
    for (col in columns) {
      row <- list(case = case$name, group = case$group, page = p, column = col$id,
                  renderer = col$renderer, expect = case$expect,
                  known = known_bug(case, col), caveat = col$caveat %||% "",
                  status = NA_character_,
                  score = NA_real_, mean = NA_real_, blob = NA_real_,
                  baseline = NA_real_,
                  note = "", reference = rel(ref_file), output = NA_character_,
                  diff = NA_character_, raw = NA_character_)
      o <- ug$outputs[ug$outputs$renderer == col$renderer & ug$outputs$page == p, ]
      miss <- via_missing(col$via)
      if (!nrow(o)) {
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
        chk <- tryCatch(switch(col$via,
          check_json = check_json(o$file, expected_strings(case, p)),
          check_meta = check_meta(o$file, {
            j <- ug$outputs$file[ug$outputs$renderer == "json" & ug$outputs$page == p]
            if (length(j)) j else NA_character_
          }),
          check_strings = check_strings(o$file, expected_strings(case, p))
        ), error = function(e) list(status = "error", note = conditionMessage(e)))
        row$status <- chk$status
        row$note <- chk$note
        if (nzchar(chk$known %||% "")) {
          k <- unique(c(strsplit(row$known, "; ")[[1]], chk$known))
          row$known <- paste(k[nzchar(k)], collapse = "; ")
        }
      } else if (is.na(ref_file) || !is.null(ref$error)) {
        row$status <- "error"
        row$note <- if (is.null(ref$error)) "reference has no such page" else {
          paste("case failed on the reference device:", first_line(ref$error))
        }
      } else {
        row$raw <- rel(o$file)
        out_png <- page_file(img_dir, case$name, col$id, p, ".png")
        diff_png <- page_file(img_dir, case$name, paste0(col$id, "-diff"), p, ".png")
        r <- tryCatch(rasterize(col, o$file, out_png, case),
                      error = function(e) list(error = conditionMessage(e)))
        if (!is.null(r$error)) {
          row$status <- "error"
          row$note <- paste("rasterize failed:", first_line(r$error))
        } else {
          cmp <- tryCatch(compare_images(ref_file, out_png, diff_png, scale,
                                         flatten = isTRUE(col$opaque)),
                          error = function(e) list(error = conditionMessage(e)))
          if (!is.null(cmp$error)) {
            row$status <- "error"
            row$note <- paste("compare failed:", first_line(cmp$error))
          } else {
            row$score <- cmp$score
            row$mean <- cmp$mean
            row$blob <- cmp$blob
            row$status <- pixel_status(case, cmp$score, cmp$blob)
            row$note <- paste(c(r$note, cmp$note)[nzchar(c(r$note, cmp$note))],
                              collapse = "; ")
            row$output <- rel(out_png)
            row$diff <- rel(diff_png)
            row$baseline <- baseline_score(case$name, col$id, p)
          }
        }
      }
      if (!is.null(ug$error)) {
        row$note <- with_caveat(row$note, paste("draw error on unigd:", first_line(ug$error)))
      }
      do.call(add_row, row)
    }
  }
  message(sprintf("  %-24s %d page(s) %5.1fs", case$name, n_pages,
                  as.numeric(Sys.time() - t0, units = "secs")))
  do.call(rbind, results)
}

jobs <- max(1L, min(jobs, length(cases)))
message(sprintf("unigd %s, %d cases, %d columns, scale %g, %d job(s)",
                utils::packageVersion("unigd"), length(cases), length(columns), scale,
                jobs))
t_start <- Sys.time()

# Largest cases first so parallel workers finish together.
cases <- cases[order(-vapply(cases, function(c) c$width * c$height, 0))]
if (jobs > 1) {
  # Each worker is a fresh R process with its own devices and Chrome session.
  cl <- parallel::makePSOCKcluster(jobs, outfile = "")
  parallel::clusterExport(cl, ls(globalenv()), envir = globalenv())
  invisible(parallel::clusterEvalQ(cl, suppressPackageStartupMessages({
    library(unigd)
    library(graphics)
    library(grDevices)
  })))
  rows <- parallel::parLapplyLB(cl, cases, run_case)
  invisible(parallel::clusterEvalQ(cl, if (!is.null(chrome)) try(chrome$close(), silent = TRUE)))
  parallel::stopCluster(cl)
} else {
  rows <- lapply(cases, run_case)
  if (!is.null(chrome)) invisible(try(chrome$close(), silent = TRUE))
}
res <- do.call(rbind, rows)
# report in case definition order
res <- res[order(match(res$case, names(visual_cases)), res$page), ]
cases <- visual_cases[names(visual_cases) %in% names(cases)]
res$change <- ifelse(is.na(res$baseline) | is.na(res$score), "",
  ifelse(res$score > res$baseline + pmax(0.5, 0.5 * res$baseline), "regressed",
    ifelse(res$score < res$baseline - pmax(0.5, 0.5 * res$baseline), "improved", "")))

utils::write.csv(res, file.path(out_dir, "results.csv"), row.names = FALSE)
env <- environment_info(tools, scale)
write_report(res, cases, columns, env, out_dir, tol_ok, tol_minor)
summary_md <- summary_markdown(res, env)
writeLines(summary_md, file.path(out_dir, "summary.md"))
if (nzchar(Sys.getenv("GITHUB_STEP_SUMMARY"))) {
  cat(summary_md, file = Sys.getenv("GITHUB_STEP_SUMMARY"), sep = "\n", append = TRUE)
}

if (update_baseline) {
  dir.create(dirname(baseline_file), showWarnings = FALSE)
  b <- res[!is.na(res$score), c("case", "column", "page", "score")]
  b$score <- round(b$score, 3)
  utils::write.csv(b, baseline_file, row.names = FALSE)
  message("baseline written to ", baseline_file)
}

message(sprintf("done in %.0fs; report: %s",
                as.numeric(Sys.time() - t_start, units = "secs"),
                normalizePath(file.path(out_dir, "index.html"))))
print(table(res$column, res$status))

if (strict && any(res$change == "regressed")) {
  message("regressions against baseline:")
  print(res[res$change == "regressed", c("case", "column", "page", "baseline", "score")])
  quit(status = 1)
}
