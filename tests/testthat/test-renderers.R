render_as <- function(as, code, ...) {
  ugd_render_inline(code, as = as, width = 300, height = 200, ...)
}


test_that("Cairo renderers fail cleanly on invalid sizes", {
  skip_if_not("png" %in% ugd_renderers()$id)
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  expect_error(ugd_render(as = "png", width = 40000, height = 100), "Rendering failed")
  if ("tiff" %in% ugd_renderers()$id) {
    expect_error(ugd_render(as = "tiff", width = 40000, height = 100), "Rendering failed")
  }
  expect_gt(length(ugd_render(as = "png", width = 300, height = 200)), 0)
})

test_that("SVG escapes font family and stays well-formed", {
  font <- systemfonts::font_info("sans")$path[1]
  fonts <- list(sans = list(plain = list(alias = "Fo\"o<&>'s", file = font)))
  for (as in c("svg", "svgp")) {
    s <- render_as(as, {
      plot.new()
      text(0.5, 0.5, "a")
    }, user_fonts = fonts)
    x <- xml2::read_xml(s)
    expect_match(s, "Fo&quot;o&lt;&amp;&gt;", fixed = TRUE)
    expect_s3_class(x, "xml_document")
  }
})

test_that("portable SVG background keeps alpha", {
  s <- render_as("svgp", plot.new(), bg = "transparent")
  bg <- xml2::xml_find_first(xml2::read_xml(s), "/d1:svg/d1:rect")
  expect_equal(xml2::xml_attr(bg, "fill"), "none")
  s <- render_as("svgp", plot.new(), bg = "#FF000080")
  bg <- xml2::xml_find_first(xml2::read_xml(s), "/d1:svg/d1:rect")
  expect_equal(xml2::xml_attr(bg, "fill"), "#FF0000")
  expect_equal(xml2::xml_attr(bg, "fill-opacity"), "0.50")
})

test_that("SVG dash lengths are in points", {
  s <- render_as("svgp", {
    plot.new()
    lines(c(0, 1), c(0.5, 0.5), lty = "dashed", lwd = 2)
  })
  line <- xml2::xml_find_first(xml2::read_xml(s), "//d1:polyline")
  # 4 units of lwd 2 at 1/96 in, in 1/72 in
  expect_equal(xml2::xml_attr(line, "stroke-dasharray"), "6.00, 6.00")
})


special_text <- "q\"uote \\ back <&> a~b^c\\d"

test_that("JSON output is valid and escapes strings", {
  skip_if_not_installed("jsonlite")
  s <- render_as("json", {
    plot.new()
    text(0.5, 0.5, special_text)
    text(0.5, 0.2, "ctrl\001char\ttab")
  })
  doc <- jsonlite::fromJSON(s, simplifyVector = FALSE)
  strs <- vapply(Filter(function(dc) dc$type == "text", doc$draw_calls),
                 `[[`, "", "str")
  expect_true(special_text %in% strs)
  expect_true("ctrl\001char\ttab" %in% strs)
  expect_match(s, "\\u0001", fixed = TRUE)
})

test_that("JSON colors keep alpha, rects have fill", {
  skip_if_not_installed("jsonlite")
  s <- render_as("json", {
    plot.new()
    rect(0, 0, 0.5, 0.5, col = "#FF000080", border = "#0000FF")
  }, bg = "transparent")
  doc <- jsonlite::fromJSON(s, simplifyVector = FALSE)
  expect_equal(doc$fill, "#FFFFFF00")
  r <- Filter(function(dc) dc$type == "rect", doc$draw_calls)[[1]]
  expect_equal(r$fill, "#FF000080")
  expect_equal(r$line$col, "#0000FF")
})

test_that("JSON paths have a fill rule, rasters interpolate, lmitre is a number", {
  skip_if_not_installed("jsonlite")
  s <- render_as("json", {
    plot.new()
    polypath(c(0.1, 0.9, 0.9, 0.1, NA, 0.3, 0.7, 0.7, 0.3),
             c(0.1, 0.1, 0.9, 0.9, NA, 0.3, 0.3, 0.7, 0.7),
             col = "red", rule = "evenodd")
    lines(c(0.1, 0.5, 0.9), c(0.1, 0.9, 0.1), ljoin = "mitre", lmitre = 1.5)
    rasterImage(as.raster(matrix(c("red", "blue"), 1)), 0, 0, 0.5, 0.5,
                interpolate = FALSE)
  })
  doc <- jsonlite::fromJSON(s, simplifyVector = FALSE)
  types <- vapply(doc$draw_calls, `[[`, "", "type")
  expect_equal(doc$draw_calls[[which(types == "path")]]$rule, "evenodd")
  expect_false(doc$draw_calls[[which(types == "raster")]]$interpolate)
  expect_equal(doc$draw_calls[[which(types == "polyline")]]$line$lmitre, 1.5)
})


test_that("meta output is valid JSON", {
  skip_if_not_installed("jsonlite")
  s <- render_as("meta", {
    plot.new()
    lines(c(0, 1), c(0, 1))
  })
  doc <- jsonlite::fromJSON(s)
  expect_true(all(c("id", "w", "h", "scale", "clips", "draw_calls") %in% names(doc)))
  expect_equal(doc$draw_calls, 1)
})

