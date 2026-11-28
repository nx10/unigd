# Self-test of the comparison on synthetic images: removed thin features must
# be caught, small shifts and identical images must pass, size mismatches
# beyond rounding must be reported. run.R stops when it fails.

selftest_draw <- function(file, scale, draw, width = 300, height = 225) {
  ragg::agg_png(file, width = width * scale, height = height * scale,
                res = 72 * scale, units = "px", bg = "white")
  grid::grid.newpage()
  draw()
  grDevices::dev.off()
  file
}

# Judged with the suite's own content_status().
compare_selftest <- function(cfg, dir = tempfile("selftest")) {
  scale <- cfg$scale
  dir.create(dir, showWarnings = FALSE)
  px <- 1 / scale  # one device pixel in bigpts
  hline <- function(y, ...) {
    grid::grid.lines(c(0.1, 0.9), grid::unit(c(y, y), "bigpts"), gp = grid::gpar(...))
  }
  scene <- function(dy = 0, thin = TRUE, grey = TRUE) function() {
    grid::grid.rect(0.5, 0.75, 0.6, 0.2, gp = grid::gpar(fill = "steelblue", col = NA))
    grid::grid.text("Reference text", 0.5, grid::unit(60 + dy, "bigpts"))
    if (thin) hline(100 + dy, lwd = 0.5, col = "black")
    if (grey) hline(130 + dy, lwd = 1, col = "grey50")
  }
  f <- function(name, ...) selftest_draw(file.path(dir, paste0(name, ".png")), scale, ...)
  ref <- f("ref", scene())
  cases <- list(
    list(name = "identical", out = f("same", scene()), expect_ok = TRUE, size_ok = TRUE),
    list(name = "shifted by 1 px", out = f("shift", scene(dy = px)), expect_ok = TRUE,
         size_ok = TRUE),
    list(name = "lwd 0.5 black line removed", out = f("nothin", scene(thin = FALSE)),
         expect_ok = FALSE, size_ok = TRUE),
    list(name = "lwd 1 grey line removed", out = f("nogrey", scene(grey = FALSE)),
         expect_ok = FALSE, size_ok = TRUE),
    list(name = "1 px larger", out = f("plus1", scene(), width = 300 + px),
         expect_ok = NA, size_ok = TRUE),
    list(name = "2 px larger", out = f("plus2", scene(), width = 300 + 2 * px),
         expect_ok = NA, size_ok = FALSE)
  )
  rows <- lapply(cases, function(k) {
    cmp <- compare_images(ref, k$out, file.path(dir, "diff.png"), scale)
    ok <- content_status(list(expect = "supported"), cmp, cfg) == "ok"
    pass <- (is.na(k$expect_ok) || ok == k$expect_ok) && cmp$size_ok == k$size_ok
    data.frame(check = k$name, score = round(cmp$score, 3), blob = cmp$blob,
               sharp = cmp$sharp, ok = ok, size_ok = cmp$size_ok, pass = pass)
  })
  do.call(rbind, rows)
}
