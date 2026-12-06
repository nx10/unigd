# Loads unigd before base R's cairo devices are first used (check.R covers
# the other order). The package source is mounted at /host.
lib <- file.path(tempdir(), "lib")
dir.create(lib)
.libPaths(c(lib, .libPaths()))
webr::install("systemfonts", repos = "https://cran.r-universe.dev", lib = lib)
untar(Sys.glob("/host/unigd_*.tgz"), exdir = lib, tar = "internal")
source("/host/.github/wasm/base_cairo.R")

library(unigd)
ugd()
plot(1:10, main = "unigd")
stopifnot(startsWith(ugd_render(as = "svg"), "<svg"))
dev.off()
base_cairo()
