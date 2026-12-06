# Markers stamped on PNG and TIFF output against Cairo drawing them.

skip_stamp <- function() {
  skip_if_not("png" %in% ugd_renderers()$id, "PNG renderer not installed")
  skip_if_not_installed("png")
}

# The open plot as PNG pixels (0 to 255), drawn with stamping on or off.
stamped_px <- function(on, zoom = 1, width = 300, height = 200) {
  old <- unigd:::unigd_test_marker_stamping_(on)
  on.exit(unigd:::unigd_test_marker_stamping_(old))
  png::readPNG(ugd_render(as = "png", zoom = zoom, width = width * zoom,
                          height = height * zoom)) * 255
}

# Largest channel difference per pixel.
px_diff <- function(a, b) {
  d <- abs(a - b)
  do.call(pmax, lapply(seq_len(dim(d)[3]), function(i) d[, , i]))
}

# Largest channel difference per pixel between stamped and Cairo output.
stamp_diff <- function(zoom = 1, width = 300, height = 200) {
  px_diff(stamped_px(FALSE, zoom, width, height), stamped_px(TRUE, zoom, width, height))
}

bigpts <- function(v) grid::unit(v, "bigpts")

test_that("markers on the subpixel grid are stamped as Cairo draws them", {
  skip_stamp()
  set.seed(1)
  # Positions on the 1/8 px grid at zoom 2, radii on the 1/16 px grid.
  x <- round(runif(300, 10, 290) * 16) / 16
  y <- round(runif(300, 10, 190) * 16) / 16
  draws <- list(
    function() grid::grid.circle(bigpts(x), bigpts(y), r = bigpts(3),
                                 gp = grid::gpar(fill = "navy", col = NA)),
    function() grid::grid.circle(bigpts(x), bigpts(y), r = bigpts(2.5),
                                 gp = grid::gpar(fill = NA, col = "black", lwd = 1.5)),
    function() grid::grid.circle(bigpts(x), bigpts(y), r = bigpts(4),
                                 gp = grid::gpar(fill = adjustcolor("gold", 0.5),
                                                 col = adjustcolor("navy", 0.7),
                                                 lty = "dashed")),
    function() grid::grid.rect(bigpts(x), bigpts(y), bigpts(4), bigpts(3),
                               gp = grid::gpar(fill = rainbow(300), col = "black"))
  )
  for (draw in draws) {
    ugd(width = 300, height = 200)
    draw()
    d <- stamp_diff(zoom = 2)
    ugd_close()
    # Rounding of pixman's arithmetic at most.
    expect_lte(max(d), 1)
  }
})

test_that("dense scatter plots stamp close to Cairo", {
  skip_stamp()
  set.seed(42)
  n <- 5000
  x <- rnorm(n)
  y <- rnorm(n)
  cols <- hcl.colors(64)[cut(x + y, 64, labels = FALSE)]
  draws <- list(
    function() plot(x, y),
    function() plot(x, y, pch = 16, col = cols),
    function() plot(x, y, pch = 21, bg = "gold"),
    function() plot(x, y, pch = 19, col = adjustcolor(cols, 0.3)),
    function() plot(x, y, pch = 22, bg = cols),
    function() plot(x, y, pch = 21, bg = "tomato", cex = runif(n, 0.3, 2))
  )
  for (zoom in c(1, 2)) {
    for (draw in draws) {
      ugd(width = 360, height = 288)
      draw()
      d <- stamp_diff(zoom, 360, 288)
      ugd_close()
      # Positions move by at most 1/16 px and radii by 1/32 px.
      expect_lt(mean(d), 1.5)
      expect_lte(quantile(d, 0.999, names = FALSE), 32)
      expect_lte(max(d), 64)
    }
  }
})

test_that("markers are drawn by Cairo outside plain state", {
  skip_stamp()
  set.seed(3)
  x <- runif(200)
  y <- runif(200)
  pts <- function() grid::grid.points(x, y, pch = 21, size = grid::unit(4, "mm"),
                                      gp = grid::gpar(fill = "gold"))
  draws <- list(
    # Pattern fill, clipping path, mask and group.
    function() {
      grad <- grid::linearGradient(c("red", "blue"))
      grid::grid.circle(x, y, r = grid::unit(2, "mm"), gp = grid::gpar(fill = grad))
    },
    function() {
      grid::pushViewport(grid::viewport(clip = grid::circleGrob(r = 0.4)))
      pts()
    },
    function() {
      grid::pushViewport(grid::viewport(mask = grid::rectGrob(
        width = 0.5, gp = grid::gpar(fill = "black"))))
      pts()
    },
    function() grid::grid.group(grid::gTree(children = grid::gList(
      grid::pointsGrob(x, y, pch = 21, gp = grid::gpar(fill = "gold")))), "xor")
  )
  for (draw in draws) {
    ugd(width = 300, height = 200)
    draw()
    d <- stamp_diff()
    ugd_close()
    expect_equal(max(d), 0)
  }
})

test_that("stamped markers keep to the clip rectangle", {
  skip_stamp()
  set.seed(3)
  ugd(width = 300, height = 200)
  # A clip with fractional pixel edges, points across them.
  grid::pushViewport(grid::viewport(x = 0.501, y = 0.497, width = 0.5013,
                                    height = 0.5021, clip = "on"))
  grid::grid.points(runif(500), runif(500), pch = 21, gp = grid::gpar(fill = "gold"))
  a <- stamped_px(FALSE)
  b <- stamped_px(TRUE)
  ugd_close()
  d <- px_diff(a, b)
  expect_lt(mean(d), 1.5)
  # Pixels on and beyond the clip's edge are drawn by Cairo.
  inner <- matrix(FALSE, nrow(d), ncol(d))
  # Matrix index i is pixel i - 1, so pixel ceiling(edge) is the first whole one.
  inner[(ceiling(200 * (1 - 0.497 - 0.5021 / 2)) + 1):floor(200 * (1 - 0.497 + 0.5021 / 2)),
        (ceiling(300 * (0.501 - 0.5013 / 2)) + 1):floor(300 * (0.501 + 0.5013 / 2))] <- TRUE
  expect_equal(max(d[!inner]), 0)
})

test_that("TIFF output is stamped", {
  skip_if_not("tiff" %in% ugd_renderers()$id, "TIFF renderer not installed")
  set.seed(5)
  ugd(width = 100, height = 80)
  on.exit(ugd_close())
  par(mar = c(0, 0, 0, 0))
  plot(rnorm(200), rnorm(200), pch = 21, bg = "gold", axes = FALSE, ann = FALSE)
  render <- function(on) {
    old <- unigd:::unigd_test_marker_stamping_(on)
    on.exit(unigd:::unigd_test_marker_stamping_(old))
    ugd_render(as = "tiff")
  }
  # Same surface as PNG, whose pixels are checked above.
  expect_false(identical(render(FALSE), render(TRUE)))
})
