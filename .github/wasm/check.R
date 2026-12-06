# Smoke test and test suite of the WebAssembly build in webR. The package
# source is mounted at /host, with the binary built by rwasm.
lib <- file.path(tempdir(), "lib")
dir.create(lib)
.libPaths(c(lib, .libPaths()))
# systemfonts >= 1.3.3 is on r-universe; repo.r-wasm.org may lag behind.
webr::install("systemfonts", repos = "https://cran.r-universe.dev", lib = lib)
for (p in c("testthat", "xml2", "jsonlite", "png", "fontquiver", "ggplot2")) {
  webr::install(p, lib = lib)
}
untar(Sys.glob("/host/unigd_*.tgz"), exdir = lib, tar = "internal")

# Base R's cairo devices before and after unigd is loaded; unigd_first.R
# covers the other order.
source("/host/.github/wasm/base_cairo.R")
base_cairo()

library(unigd)
print(ugd_renderers()[, c("id", "mime")])
stopifnot(all(c("svg", "svgp", "png", "pdf", "json") %in% ugd_renderers()$id))

ugd(width = 600, height = 400)
plot(1:10, main = "base")
print(ggplot2::ggplot(mtcars, ggplot2::aes(wt, mpg)) + ggplot2::geom_point())
stopifnot(ugd_state()$hsize == 2)
for (page in 1:2) {
  for (size in list(c(400, 300), c(1000, 700))) {
    svg <- ugd_render(page = page, width = size[1], height = size[2], as = "svgp")
    png <- ugd_render(page = page, width = size[1], height = size[2], as = "png")
    pdf <- ugd_render(page = page, width = size[1], height = size[2], as = "pdf")
    stopifnot(
      startsWith(svg, "<svg"),
      identical(png[2:4], charToRaw("PNG")),
      identical(pdf[1:4], charToRaw("%PDF"))
    )
  }
}
ugd_remove(page = 1)
stopifnot(ugd_state()$hsize == 1)
dev.off()
base_cairo()

Sys.setenv(NOT_CRAN = "true")
testthat::test_dir("/host/tests/testthat", package = "unigd",
                   load_package = "installed", stop_on_failure = TRUE)
