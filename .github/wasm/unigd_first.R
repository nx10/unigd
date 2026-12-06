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

# unigd's own Cairo output after base R's Cairo devices have run.
head_bytes <- function(x, n) {
  if (is.character(x)) charToRaw(substr(x, 1, n)) else x[seq_len(n)]
}
ugd()
plot(1:10, main = "unigd after base cairo", lty = 2)
stopifnot(
  identical(head_bytes(ugd_render(as = "png"), 4), as.raw(c(0x89, 0x50, 0x4e, 0x47))),
  identical(head_bytes(ugd_render(as = "pdf"), 4), charToRaw("%PDF"))
)
dev.off()
cat("unigd cairo output after base cairo: ok\n")
