# Pages store their draw calls as a stream of records in chunks (see
# src/draw_data.h). These cases cross chunk and run boundaries.

json_calls <- function() {
  jsonlite::fromJSON(ugd_render(as = "json"), simplifyVector = FALSE)$draw_calls
}

test_that("runs of circles keep every point and style across chunks", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  n <- 6000 # more circles than fit in one 64 KiB chunk
  x <- (seq_len(n) %% 97) / 97
  y <- (seq_len(n) %% 89) / 89
  cols <- ifelse(seq_len(n) %% 1000 < 500, "#FF0000", "#0000FF")
  points(x, y, col = cols)
  dc <- json_calls()
  expect_length(dc, n)
  expect_true(all(vapply(dc, function(d) d$type, "") == "circle"))
  got_x <- vapply(dc, function(d) d$x, 0)
  expect_equal(got_x, grconvertX(x, "user", "device"), tolerance = 0.006)
  got_col <- vapply(dc, function(d) d$line$col, "")
  expect_equal(got_col, cols)
  meta <- jsonlite::fromJSON(ugd_render(as = "meta"))
  expect_equal(meta$draw_calls, n)
})

test_that("style changes between graphics operations are kept", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  for (i in 1:20) {
    segments(0, i / 21, 1, i / 21, lwd = i %% 3 + 1, lty = i %% 2 + 1,
             col = c("red", "green")[i %% 2 + 1])
    text(0.5, i / 21, "t", font = i %% 2 + 1, cex = 1 + i %% 2)
  }
  dc <- json_calls()
  expect_length(dc, 40)
  lines <- Filter(function(d) d$type == "line", dc)
  expect_equal(vapply(lines, function(d) d$line$lwd, 0), (1:20 %% 3 + 1))
  expect_equal(vapply(lines, function(d) d$line$lty, 0), ifelse(1:20 %% 2 + 1 == 1, 0, 68))
  texts <- Filter(function(d) d$type == "text", dc)
  expect_equal(vapply(texts, function(d) d$weight, 0), ifelse(1:20 %% 2 + 1 == 2, 700, 400))
  expect_equal(vapply(texts, function(d) d$fontsize, 0), 12 * (1 + 1:20 %% 2))
})

test_that("records larger than a chunk are kept", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  n <- 10000
  lines(seq(0, 1, length.out = n), rep(0.5, n))
  m <- matrix(rep(c("#000000", "#FFFFFF"), length.out = 200 * 150), 150)
  rasterImage(as.raster(m), 0, 0, 1, 1, interpolate = FALSE)
  long <- strrep("ab", 40000)
  text(0.5, 0.5, long)
  points(0.5, 0.5)
  dc <- json_calls()
  expect_equal(vapply(dc, function(d) d$type, ""),
               c("polyline", "raster", "text", "circle"))
  expect_length(dc[[1]]$points, n)
  expect_equal(c(dc[[2]]$raster$w, dc[[2]]$raster$h), c(200, 150))
  expect_equal(dc[[3]]$str, long)
})

test_that("drawing after a render appends to the page", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  points(runif(3000), runif(3000))
  before <- ugd_render(as = "json")
  points(0.5, 0.5, pch = 19, col = "red")
  dc <- json_calls()
  expect_length(dc, 3001)
  expect_equal(dc[[3001]]$fill, "#FF0000")
  expect_equal(jsonlite::fromJSON(before, simplifyVector = FALSE)$draw_calls, dc[1:3000])
})
