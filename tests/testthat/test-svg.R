test_that("SVG contains plot text", {
  ugd()
  plot.new()
  teststr <- "Some text abc123"
  text(0, 0, teststr)
  svg <- ugd_render()
  dev.off()
  expect_true(grepl(teststr, svg, fixed = TRUE))
})

test_that("boxplot returns valid SVG", {
  expect_warning(xmlSVG({
    boxplot(rnorm(10))
  }), regexp = NA)
})

#test_that("Append CSS with extra_css", {
#  testcss <- ".httpgd polyline { stroke: green; }"
#  ugd(webserver=F, extra_css = testcss)
#  plot(1)
#  svg <- ugd_render()
#  dev.off()
#  expect_true(grepl(testcss, svg, fixed = TRUE))
#})

test_that("background rect uses absolute page size (#51)", {
  for (fmt in c("svg", "svgp")) {
    for (zoom in c(1, 2)) {
      x <- xml2::read_xml(ugd_render_inline(plot.new(),
        width = 400, height = 300, zoom = zoom, as = fmt
      ))
      vb <- as.numeric(strsplit(xml2::xml_attr(x, "viewBox"), " ")[[1]])
      bg <- xml2::xml_find_first(x, "./d1:rect")
      # Qt's SVG renderer does not support % sizes (#51)
      expect_false(grepl("%", xml2::xml_attr(bg, "width"), fixed = TRUE))
      expect_false(grepl("%", xml2::xml_attr(bg, "height"), fixed = TRUE))
      expect_equal(as.numeric(xml2::xml_attr(bg, "width")), vb[3])
      expect_equal(as.numeric(xml2::xml_attr(bg, "height")), vb[4])
    }
  }
})

test_that("text preserves leading, trailing and repeated spaces (#45)", {
  plot_spaces <- function() {
    plot.new()
    text(0.5, 0.5, " a  b ")
  }
  # textLength includes the spaces, so renderers must not collapse them
  x <- xml2::read_xml(ugd_render_inline(plot_spaces(), as = "svg"))
  style <- xml2::xml_text(xml2::xml_find_first(x, "//d1:style"))
  expect_match(style, "[.]httpgd text [{][[:space:]]*white-space: pre;")
  text <- xml2::xml_find_first(x, ".//d1:text")
  expect_equal(xml2::xml_attr(text, "space"), "preserve")
  expect_equal(xml2::xml_text(text), " a  b ")

  x <- xml2::read_xml(ugd_render_inline(plot_spaces(), as = "svgp"))
  text <- xml2::xml_find_first(x, ".//d1:text")
  expect_equal(xml2::xml_attr(text, "space"), "preserve")
  expect_equal(xml2::xml_text(text), " a  b ")
})
