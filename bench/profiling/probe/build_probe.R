#!/usr/bin/env Rscript
# Build a probe-instrumented copy of unigd into a separate library. Every
# probe/*.cpp (perf_probe.cpp, p5_dump.cpp) is added to the package sources.
#
# Usage: Rscript bench/profiling/probe/build_probe.R <pkg_dir> <build_dir> <lib>
#   pkg_dir    unigd source checkout (left untouched)
#   build_dir  scratch dir; the package is copied here and perf_probe.cpp added
#   lib        library to install the instrumented build into
#
# The probe functions are internal: unigd:::perf_sizeof_() etc.

args <- commandArgs(trailingOnly = TRUE)
stopifnot(length(args) == 3)
pkg_dir <- normalizePath(args[[1]])
build_dir <- args[[2]]
lib <- args[[3]]
probe_src <- list.files(file.path(pkg_dir, "bench", "profiling", "probe"),
                        pattern = "\\.cpp$", full.names = TRUE)

dst <- file.path(build_dir, "unigd")
unlink(dst, recursive = TRUE)
dir.create(dst, recursive = TRUE)
keep <- setdiff(list.files(pkg_dir, all.files = TRUE, no.. = TRUE),
                c(".git", "bench", "vignettes", "tests"))
file.copy(file.path(pkg_dir, keep), dst, recursive = TRUE)
# Build artifacts from earlier in-place builds would be picked up otherwise.
unlink(list.files(file.path(dst, "src"), pattern = "\\.(o|dll|so)$", full.names = TRUE))
file.copy(probe_src, file.path(dst, "src", basename(probe_src)), overwrite = TRUE)
# Drop vignette build so R CMD INSTALL does not need knitr.
desc <- read.dcf(file.path(dst, "DESCRIPTION"))
desc <- desc[, setdiff(colnames(desc), "VignetteBuilder"), drop = FALSE]
write.dcf(desc, file.path(dst, "DESCRIPTION"))

cpp11::cpp_register(dst, quiet = TRUE)

dir.create(lib, showWarnings = FALSE, recursive = TRUE)
status <- system2(file.path(R.home("bin"), "R"),
                  c("CMD", "INSTALL", "--no-multiarch", "--no-test-load",
                    paste0("--library=", shQuote(lib)), shQuote(dst)))
if (status != 0) stop("install failed")
