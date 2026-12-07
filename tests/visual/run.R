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
#   --jobs=N            worker processes (default: cores, max 8); 0 runs in
#                       this process (no crash isolation, easier debugging)
#   --timeout=SECONDS   per case (default 300)
#   --update-baseline   write current results as this platform's baseline
#   --strict            exit non-zero on regressions, missing results and
#                       results the baseline lacks (improvements are reported)
#   --no-chrome         skip headless Chrome rasterization
#   --selftest          only run the comparison self-test

local({
  args <- commandArgs(trailingOnly = FALSE)
  f <- sub("^--file=", "", grep("^--file=", args, value = TRUE))
  here <- if (length(f)) dirname(normalizePath(f)) else file.path("tests", "visual")
  assign("visual_dir", normalizePath(here), envir = globalenv())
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
case_timeout <- as.integer(opt("timeout", 300))

# Score thresholds in percent of differing pixels.
tol_ok <- 0.5
tol_minor <- 2

st <- compare_selftest(list(scale = scale, tol_ok = tol_ok, tol_minor = tol_minor))
if (!all(st$pass) || isTRUE(opt("selftest", FALSE))) print(st)
if (!all(st$pass)) stop("comparison self-test failed")
if (isTRUE(opt("selftest", FALSE))) quit(status = 0)

img_dir <- file.path(out_dir, "img")
raw_dir <- file.path(out_dir, "raw")
dir.create(img_dir, recursive = TRUE, showWarnings = FALSE)
dir.create(raw_dir, recursive = TRUE, showWarnings = FALSE)
# absolute, since workers and the TikZ rasterizer use other directories
out_dir <- normalizePath(out_dir)
img_dir <- normalizePath(img_dir)
raw_dir <- normalizePath(raw_dir)
unlink(list.files(img_dir, full.names = TRUE))
unlink(list.files(raw_dir, full.names = TRUE))

# Report columns: a renderer plus the way its output is checked. Every column
# is reported; a renderer missing from ugd_renderers() gives error rows.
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
  list(id = "meta", renderer = "meta", via = "check_meta"),
  list(id = "strings", renderer = "strings", via = "check_strings")
)
if (!is.null(renderer_filter)) {
  keep <- strsplit(renderer_filter, ",")[[1]]
  columns <- Filter(function(c) c$renderer %in% keep, columns)
}

cases <- visual_cases
if (!is.null(case_filter)) cases <- cases[grepl(case_filter, names(cases))]
if (!length(cases)) stop("--cases=", case_filter, " matches no case", call. = FALSE)
if (!length(columns)) stop("--renderers=", renderer_filter, " matches no column", call. = FALSE)

tools <- tools_available()
cfg <- list(
  visual_dir = visual_dir, scale = scale, img_dir = img_dir, raw_dir = raw_dir,
  columns = columns, available = unigd::ugd_renderers()$id, tools = tools,
  tol_ok = tol_ok, tol_minor = tol_minor
)

isolated <- jobs > 0 && requireNamespace("callr", quietly = TRUE)
message(sprintf("unigd %s, %d cases, %d columns, scale %g, %s",
                utils::packageVersion("unigd"), length(cases), length(columns), scale,
                if (isolated) sprintf("%d worker(s)", min(jobs, length(cases))) else "in process"))
t_start <- Sys.time()

# Largest cases first so workers finish together.
order_cases <- cases[order(-vapply(cases, function(c) c$width * c$height, 0))]
rows <- if (isolated) {
  run_pool(order_cases, cfg, jobs, case_timeout)
} else {
  run_sequential(order_cases, cfg)
}
# In isolated runs, cases with transient errors (a tool or the case timed
# out, a worker died or could not run the case; Ghostscript has hung for the
# whole tool timeout on CI) run once more, at most retry_max of them, so a
# one-off hang does not fail the run. Deterministic errors are not retried.
# Retried cases keep a note with the first error.
retry_max <- 10
transient <- "timed out|worker died|worker failed|could not start"
first_transient <- function(r) {
  hit <- r$status %in% "error" & grepl(transient, r$note)
  if (any(hit)) r$note[hit][1] else NA_character_
}
retried <- character()
if (isolated) {
  first <- vapply(rows, first_transient, "")
  retried <- utils::head(names(rows)[!is.na(first)], retry_max)
}
if (length(retried)) {
  message("retrying case(s) with transient errors: ", paste(retried, collapse = ", "))
  for (name in retried) remove_case_outputs(name, cfg)
  rows[retried] <- run_pool(order_cases[retried], cfg, jobs, case_timeout)
  for (name in retried) {
    r <- rows[[name]]
    again <- isTRUE(any(r$status == "error", na.rm = TRUE))
    tag <- paste(if (again) "retried after:" else "passed on retry:", first[[name]])
    r$note <- vapply(r$note, function(n) join(c(tag, n)), "", USE.NAMES = FALSE)
    rows[[name]] <- r
  }
}
res <- do.call(rbind, unname(rows))
res <- res[order(match(res$case, names(visual_cases)), res$page), ]
rownames(res) <- NULL

platform <- tolower(Sys.info()[["sysname"]])
baseline_file <- file.path(visual_dir, "baselines", paste0(platform, ".csv"))
res <- apply_baseline(res, read_baseline(baseline_file), scale)
res <- res[order(match(res$case, names(visual_cases)), res$page), ]

utils::write.csv(res, file.path(out_dir, "results.csv"), row.names = FALSE)
env <- environment_info(tools, scale)
write_report(res, cases, columns, env, out_dir, tol_ok, tol_minor)
summary_md <- summary_markdown(res, env)
if (length(retried)) {
  summary_md <- c(summary_md, "", "### Retried", "",
                  sprintf("- %s: %s", retried, first[retried]))
}
writeLines(summary_md, file.path(out_dir, "summary.md"))
if (nzchar(Sys.getenv("GITHUB_STEP_SUMMARY"))) {
  cat(summary_md, file = Sys.getenv("GITHUB_STEP_SUMMARY"), sep = "\n", append = TRUE)
}

if (update_baseline) {
  write_baseline(res, baseline_file)
  message("baseline written to ", baseline_file)
}

message(sprintf("done in %.0fs; report: %s",
                as.numeric(Sys.time() - t_start, units = "secs"),
                normalizePath(file.path(out_dir, "index.html"))))
print(table(res$column, res$status))

changed <- res[res$change != "", ]
if (nrow(changed)) {
  message(sum(changed$change == "regressed"), " regression(s), ",
          sum(changed$change == "new"), " new result(s) and ",
          sum(changed$change == "improved"), " improvement(s) against the baseline")
  print(changed[, c("case", "column", "page", "change", "baseline_status", "status",
                    "baseline_score", "score")])
  # Improvements do not fail: the toolchain (Chrome, ragg, Ghostscript) is not
  # pinned and may drift.
  if (strict && any(changed$change %in% c("regressed", "new"))) {
    message("If the change is intended, refresh the baseline (see tests/visual/README.md).")
    quit(status = 1)
  }
}
