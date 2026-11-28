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
      expect_equal(as.numeric(xml2::xml_attr(bg, "width")), vb[3])
      expect_equal(as.numeric(xml2::xml_attr(bg, "height")), vb[4])
    }
  }
})
