# Draws with base R's cairo devices (grDevices' cairo.so), text and dashes
# included. unigd links its own cairo; loading it must not break these.
base_cairo <- function() {
  draw <- function() {
    plot(1:10, type = "l", lty = 2, main = "base cairo")
    text(5, 5, "text")
  }
  f <- tempfile(fileext = ".png")
  png(f, 400, 300, type = "cairo")
  draw()
  dev.off()
  stopifnot(identical(readBin(f, "raw", 4)[2:4], charToRaw("PNG")))
  f <- tempfile(fileext = ".svg")
  svg(f, 4, 3)
  draw()
  dev.off()
  stopifnot(any(startsWith(readLines(f, 5), "<svg")))
  message("base cairo devices: ok")
}
