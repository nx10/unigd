count_pdf_pages <- function(file) {
  raw <- readBin(file, "raw", file.size(file))
  length(grepRaw("/Type /Page[^s]", raw, all = TRUE))
}

close_devices <- function(devs) {
  for (d in rev(devs)) {
    if (d %in% dev.list()) dev.off(d)
  }
}

# Give queued R thread tasks a chance to run (event processing differs by
# platform: Sys.sleep() runs input handlers on POSIX, evaluation pumps window
# messages on Windows).
pump_events <- function(rounds = 20) {
  for (i in seq_len(rounds)) {
    Sys.sleep(0.01)
    x <- 0
    for (j in 1:2000) x <- x + 1
  }
}

# A wall-clock time or timeout scaled by UNIGD_SLOW_TESTS (a factor, for
# runs under valgrind or sanitizers).
slow <- function(x) {
  f <- suppressWarnings(as.numeric(Sys.getenv("UNIGD_SLOW_TESTS", "1")))
  x * if (is.na(f) || f < 1) 1 else f
}

# WebAssembly (webR) has no threads and cannot start processes.
skip_on_wasm <- function(why) {
  testthat::skip_if(R.version$os == "emscripten", paste("not in WebAssembly:", why))
}

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

types <- function(dcs) vapply(dcs, function(d) d$type, "")

# Runs `draw` (lines of R code) on a new 300 x 200 page in an R subprocess,
# where errors reach top level. A grob of class "unigd_fail" draws a small
# circle and fails ("drawing failed") from its `fail_at`-th drawing on. Then a
# client renders the page at 333 x 222 and the script draws another circle.
# Returns the output and, by key: the width served to the client, the draw
# call types of the page and of its replay, and the values of `report`
# (named R expressions; `doc()` is the page as JSON).
run_top_level_error <- function(draw, report = character(), fail_at = 1) {
  skip_on_wasm("starts R subprocesses")
  skip_on_cran()
  # The TSan job: a subprocess cannot load the instrumented unigd.
  skip_if(nzchar(Sys.getenv("UNIGD_NO_SUBPROCESS")), "R subprocesses disabled")
  skip_if(getRversion() < "4.4.0", "needs options(catch.script.errors)")
  script <- tempfile(fileext = ".R")
  on.exit(unlink(script))
  writeLines(c(
    "options(catch.script.errors = TRUE)",
    sprintf(".libPaths(%s)", paste(deparse(.libPaths()), collapse = "")),
    "library(unigd)",
    "ugd(width = 300, height = 200)",
    "d <- dev.cur()",
    "grid::grid.newpage()",
    "n <- 0",
    "registerS3method('drawDetails', 'unigd_fail', function(x, recording) {",
    "  n <<- n + 1",
    "  grid::grid.circle(r = 0.1)",
    sprintf("  if (n >= %d) stop('drawing failed')", fail_at),
    "}, envir = asNamespace('grid'))",
    draw,
    "{",
    "  unigd:::unigd_test_call_start_(d, 'render', 333, 222)",
    "  unigd:::unigd_test_call_poll_(3000)",
    "  r <- unigd:::unigd_test_call_finish_()",
    "}",
    "cat('served', sub('.* width=\"([^\"]*)\".*', '\\\\1',",
    "  regmatches(r$output, regexpr('<svg[^>]*>', r$output))), '\\n')",
    "grid::grid.circle(r = 0.05)",
    "doc <- function(...) jsonlite::fromJSON(ugd_render(as = 'json', ...),",
    "  simplifyVector = FALSE)",
    "types <- function(...) vapply(doc(...)$draw_calls, function(d) d$type, '')",
    "cat('page', types(), '\\n')",
    "cat('replay', types(width = 333, height = 222), '\\n')",
    sprintf("cat('%s', %s, '\\n')", names(report), report)
  ), script)
  out <- suppressWarnings(system2(file.path(R.home("bin"), "Rscript"), shQuote(script),
                                  stdout = TRUE, stderr = TRUE))
  keys <- c("served", "page", "replay", names(report))
  values <- vapply(keys, function(key) {
    l <- grep(paste0("^", key, " "), out, value = TRUE)
    if (length(l) == 0) NA_character_ else trimws(sub(paste0("^", key, " "), "", l[1]))
  }, "")
  list(output = paste(out, collapse = "\n"), values = values)
}

# Numbers in text output (TikZ), so tests do not depend on how they are written.
num_re <- "-?[0-9]*[.]?[0-9]+"
nums <- function(s) as.numeric(regmatches(s, gregexpr(num_re, s))[[1]])
