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

