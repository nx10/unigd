# Draw stats: counts of what a page draws, kept as R draws (DrawStats in
# src/draw_data.h), in the "meta" renderer and the C API.

stats_of <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "meta", ...))$stats
}

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

zero_stats <- list(
  markers = 0, rects = 0, segments = 0, paths = 0, vertices = 0, texts = 0,
  text_bytes = 0, glyph_runs = 0, glyphs = 0, glyph_points = 0, rasters = 0,
  raster_pixels = 0, group_uses = 0
)

# The stats of the draw calls of a JSON document, for pages without
# patterns, masks, groups, clipping paths and glyph runs.
stats_from_json <- function(doc) {
  s <- zero_stats
  for (d in doc$draw_calls) {
    switch(d$type,
      circle = s$markers <- s$markers + 1,
      rect = s$rects <- s$rects + 1,
      line = s$segments <- s$segments + 1,
      polyline = ,
      polygon = ,
      path = {
        s$paths <- s$paths + 1
        s$vertices <- s$vertices + length(d$points)
      },
      text = {
        s$texts <- s$texts + 1
        s$text_bytes <- s$text_bytes + nchar(d$str, type = "bytes")
      },
      raster = {
        s$rasters <- s$rasters + 1
        s$raster_pixels <- s$raster_pixels + d$raster$w * d$raster$h
      }
    )
  }
  s
}

mixed_plot <- function() {
  set.seed(1)
  plot(1:50, cumsum(rnorm(50)), type = "b", main = "Stats é")
  polygon(c(10, 20, 15), c(0, 2, 4), col = "grey")
  polypath(c(5, 10, 10, 5, NA, 6, 9, 9, 6), c(0, 0, 3, 3, NA, 1, 1, 2, 2),
           col = "red", rule = "evenodd")
  rect(30, -2, 40, 0, col = "blue")
  segments(1, 1, 50, 1)
  rasterImage(as.raster(matrix(c(0, 1, 1, 0), 2) * 0.5), 40, 2, 45, 4)
  text(25, 3, c("a", "bb", "ü"))
}

test_that("stats count each kind of draw call", {
  skip_if_not_installed("jsonlite")
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  mixed_plot()
  s <- stats_of()
  expect_equal(s, stats_from_json(json_doc()))
  expect_gt(s$markers, 0)
  expect_gt(s$paths, 2)
  expect_equal(s$rasters, 1)
  expect_equal(s$raster_pixels, 4)
  expect_gt(s$text_bytes, s$texts)
})

test_that("stats follow drawing, replays, new pages and clears", {
  skip_if_not_installed("jsonlite")
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  plot.new()
  expect_equal(stats_of(), zero_stats)
  # Several graphics calls append to the page; runs cross chunks.
  for (i in 1:3) points(runif(4000), runif(4000))
  expect_equal(stats_of()$markers, 12000)
  first <- ugd_render(as = "meta")
  points(0.5, 0.5)
  expect_equal(stats_of()$markers, 12001)
  expect_equal(jsonlite::fromJSON(first)$stats$markers, 12000)
  # A replay at a new size rebuilds the page.
  expect_equal(stats_of(width = 500, height = 300)$markers, 12001)
  expect_equal(stats_of()$markers, 12001)
  # A new page starts from zero, the old one keeps its stats.
  plot.new()
  lines(c(0, 1), c(0, 1))
  expect_equal(stats_of()$paths, 1)
  expect_equal(stats_of()$markers, 0)
  expect_equal(stats_of(page = 1)$markers, 12001)
  # grid.newpage() on the same page clears it
  grid::grid.newpage()
  expect_equal(stats_of(), zero_stats)
})

test_that("patterns, masks, groups and clipping paths count their content once", {
  skip_if_not_installed("jsonlite")
  skip_if(getRversion() < "4.2.0")
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  grid::grid.newpage()
  dot <- grid::circleGrob(r = grid::unit(2, "mm"))
  # One pattern used by two rects.
  pat <- grid::pattern(dot, width = grid::unit(5, "mm"), height = grid::unit(5, "mm"),
                       extend = "repeat")
  grid::grid.rect(x = c(0.25, 0.75), width = 0.2, height = 0.2,
                  gp = grid::gpar(fill = pat))
  doc <- json_doc()
  expect_length(doc$patterns, 1)
  s <- stats_of()
  expect_equal(s$rects, 2)
  expect_equal(s$markers, 1)

  # One mask for two rects.
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = dot))
  grid::grid.rect(width = 0.5)
  grid::grid.rect(width = 0.3)
  grid::popViewport()
  doc <- json_doc()
  expect_length(doc$masks, 1)
  s <- stats_of()
  expect_equal(s$rects, 2)
  expect_equal(s$markers, 1)

  # A clipping path for two circles: its rect is a polygon of the path.
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(clip = grid::rectGrob(width = 0.5, height = 0.5)))
  grid::grid.circle(r = 0.4)
  grid::grid.circle(r = 0.3)
  grid::popViewport()
  s <- stats_of()
  expect_equal(s$markers, 2)
  expect_equal(s$paths, 1)
  expect_equal(s$vertices, 4)
  # Pushed again, grid sets it again: a second clipping path.
  grid::pushViewport(grid::viewport(clip = grid::rectGrob(width = 0.5, height = 0.5)))
  grid::grid.circle(r = 0.2)
  grid::popViewport()
  clips <- Filter(function(c) !is.null(c$path), json_doc()$clips)
  expect_length(clips, 2)
  expect_equal(stats_of()$paths, 2)

  # A group defined once and used twice.
  grid::grid.newpage()
  grid::grid.define(grid::circleGrob(r = 0.1), name = "g")
  grid::grid.use("g", transform = grid::viewportTransform)
  grid::pushViewport(grid::viewport(x = 0.2, width = 0.3))
  grid::grid.use("g", transform = grid::viewportTransform)
  grid::popViewport()
  doc <- json_doc()
  expect_length(doc$groups, 1)
  s <- stats_of()
  expect_equal(s$group_uses, 2)
  expect_equal(s$markers, 1)

  # A stroked path of two circles.
  grid::grid.newpage()
  grid::grid.stroke(grid::circleGrob(x = c(0.3, 0.6), r = 0.1))
  s <- stats_of()
  expect_equal(s$paths, 1)
  expect_equal(s$markers, 2)
})

test_that("glyph runs count their glyphs and outline points", {
  skip_if_not_installed("jsonlite")
  skip_if_not_installed("fontquiver")
  skip_if(getRversion() < "4.3.0")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  file <- fontquiver::font("Liberation", "Sans", "Regular")$ttf
  gi <- systemfonts::glyph_info(c("H", "i"), path = file, index = 0L, size = 24)
  info <- grDevices::glyphInfo(
    gi$index, c(0, gi$x_advance[1]), c(0, 0), 1L, 24,
    grDevices::glyphFontList(grDevices::glyphFont(file, 0L, "Liberation Sans", 400,
                                                  "normal")),
    grDevices::glyphWidth(sum(gi$x_advance)), grDevices::glyphHeight(24)
  )
  grid::grid.glyph(info)
  s <- stats_of()
  expect_equal(s$glyph_runs, 1)
  expect_equal(s$glyphs, 2)
  expect_gt(s$glyph_points, 8)
})

test_that("the C API reports the stats of stored plots", {
  skip_if_not_installed("jsonlite")
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  mixed_plot()
  id <- ugd_id()$id
  meta <- jsonlite::fromJSON(ugd_render(as = "meta"))
  for (plot_id in c(-1, id)) {
    st <- unigd_test_plot_stats_(dev.cur(), plot_id, 0)
    expect_equal(st$width, 400)
    expect_equal(st$height, 300)
    expect_equal(st$draw_calls, meta$draw_calls)
    expect_equal(st[names(zero_stats)], meta$stats)
  }
  expect_null(unigd_test_plot_stats_(dev.cur(), id + 100, 0))
  # A client that knows fewer members gets only those.
  st <- unigd_test_plot_stats_(dev.cur(), -1, 24)
  expect_equal(st$size, 24)
  expect_equal(st$height, 300)
  expect_equal(st$draw_calls, -1)
  # Whole members only
  expect_equal(unigd_test_plot_stats_(dev.cur(), -1, 30)$size, 24)
  # Too small to hold the size
  expect_null(unigd_test_plot_stats_(dev.cur(), -1, 4))
  expect_equal(unigd_test_plot_stats_(dev.cur(), -1, 0)$size,
               8 + 2 * 8 + 14 * 8)
})

test_that("the API revision follows the unigd version", {
  expect_equal(unigd_test_api_revision_of_("unigd 0.2.0"), 0L)
  expect_equal(unigd_test_api_revision_of_("unigd 0.2.0.9001"), 0L)
  expect_equal(unigd_test_api_revision_of_("unigd 0.2.0.9002"), 1L)
  expect_equal(unigd_test_api_revision_of_("unigd 0.2.0.9004"), 1L)
  expect_equal(unigd_test_api_revision_of_("unigd 0.2.0.9005"), 2L)
  expect_equal(unigd_test_api_revision_of_("unigd 0.2.1"), 2L)
  expect_equal(unigd_test_api_revision_of_("unigd 1.0.0"), 2L)
  expect_equal(unigd_test_api_revision_of_("other 1.0.0"), 0L)
})

test_that("the version string of the C API matches DESCRIPTION", {
  ugd()
  on.exit(dev.off())
  expect_identical(ugd_info()$version$unigd, as.character(packageVersion("unigd")))
})
