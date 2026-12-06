#!/usr/bin/env Rscript
# Runs the benchmark and writes the results, charts and plot thumbnails for
# the pkgdown article vignettes/articles/benchmark.Rmd.
#
# Usage, from the package root: Rscript bench/run.R

source(file.path("bench", "benchmark.R"))
out_dir <- file.path("vignettes", "articles")
dir.create(out_dir, showWarnings = FALSE, recursive = TRUE)

save_example_plots(out_dir)
results <- run_benchmarks()
saveRDS(results, file.path(out_dir, "bench_results.rds"))
save_benchmark_charts(results, out_dir)
