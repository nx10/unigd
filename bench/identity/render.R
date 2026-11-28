#!/usr/bin/env Rscript
# Renders the identity cases (cases.R) with every unigd renderer and writes
# the raw output, so two builds can be compared byte for byte (compare.R).
#
# Usage: Rscript bench/identity/render.R <out_dir> [lib] [case_regex]
#   lib         library holding the unigd build under test
#   case_regex  only cases whose name matches
#
# For each case and step, <out_dir>/<case>/<step>.<renderer> holds what
# ugd_render() returned (<step>.<renderer>.err the error message). Steps: every
# page as drawn, ugd_save() of the last page, a 2x zoom, and a replay (a
# resize, or the case's own replay steps).
#
# Every case runs in a fresh R process: some output depends on what the
# process did before (Cairo's font caches, for one), which would differ
# between two runs that do not render the same cases in the same order.
#
# Run both builds with the same R, fonts and packages; compare.R removes
# timestamps and random IDs before comparing.

args <- commandArgs(trailingOnly = TRUE)
stopifnot(length(args) >= 1)
out_dir <- args[[1]]
lib <- if (length(args) >= 2) args[[2]] else ""
if (nzchar(lib)) .libPaths(c(lib, .libPaths()))
case_regex <- if (length(args) >= 3) args[[3]] else ""
# Internal: the one case a child process renders.
only_case <- if (length(args) >= 4) args[[4]] else ""

script_dir <- local({
  f <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
  dirname(normalizePath(f))
})
repo <- normalizePath(file.path(script_dir, "..", ".."))

suppressPackageStartupMessages(library(unigd))
source(file.path(script_dir, "cases.R"))

renderers <- ugd_renderers()$id
case_dir <- NULL
light <- FALSE

write_out <- function(path, x) {
  if (is.character(x)) x <- charToRaw(paste(x, collapse = "\n"))
  writeBin(x, path)
}

# Renders every renderer for one step (all arguments go to ugd_render()).
out <- function(step, ...) {
  rs <- if (light) c("svg", "json", "png", "meta", "strings", "tikz") else renderers
  for (r in rs) {
    path <- file.path(case_dir, paste0(step, ".", r))
    res <- tryCatch(ugd_render(..., as = r), error = function(e) e)
    if (inherits(res, "error")) {
      writeLines(conditionMessage(res), paste0(path, ".err"))
    } else {
      write_out(path, res)
    }
  }
}

save_all <- function(step) {
  for (r in renderers) {
    path <- file.path(case_dir, paste0(step, ".", r))
    tmp <- tempfile(fileext = paste0(".", r))
    res <- tryCatch(ugd_save(tmp, as = r), error = function(e) e)
    if (inherits(res, "error")) {
      writeLines(conditionMessage(res), paste0(path, ".err"))
    } else {
      file.copy(tmp, path, overwrite = TRUE)
    }
    unlink(tmp)
  }
}

cases <- identity_cases(repo)
if (nzchar(case_regex)) cases <- Filter(function(c) grepl(case_regex, c$name), cases)
dir.create(out_dir, showWarnings = FALSE, recursive = TRUE)

if (!nzchar(only_case)) {
  rscript <- file.path(R.home("bin"), "Rscript")
  failed <- character()
  for (case in cases) {
    t0 <- Sys.time()
    status <- system2(rscript, c(shQuote(file.path(script_dir, "render.R")),
                                 shQuote(out_dir), shQuote(lib), ".",
                                 shQuote(case$name)))
    if (status != 0) failed <- c(failed, case$name)
    message(sprintf("%-40s %6.1f s%s", case$name,
                    as.numeric(Sys.time() - t0, units = "secs"),
                    if (status != 0) "  FAILED" else ""))
  }
  if (length(failed)) stop("cases failed: ", paste(failed, collapse = ", "))
  quit(status = 0)
}

for (case in Filter(function(c) c$name == only_case, cases)) {
  case_dir <- file.path(out_dir, case$name)
  dir.create(case_dir, showWarnings = FALSE)
  light <- grepl("_1e\\+05$", case$name)
  do.call(ugd, c(list(width = case$width, height = case$height, bg = case$bg),
                 case$args))
  set.seed(42)
  err <- tryCatch({
    suppressWarnings(suppressMessages(case$draw()))
    NULL
  }, error = function(e) conditionMessage(e))
  if (!is.null(err)) writeLines(err, file.path(case_dir, "draw.err"))
  n <- ugd_state()$hsize
  for (p in seq_len(n)) out(paste0("page", p), page = p)
  if (!light) {
    save_all("save")
    out("zoom2", zoom = 2)
  }
  if (is.null(case$replay)) {
    out("replay", width = case$width + 37, height = case$height + 23)
  } else {
    case$replay(case)
  }
  dev.off()
}
