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

test_that("runs of shapes with the same style share one style group", {
  draw <- function() {
    plot.new()
    points(c(0.1, 0.2, 0.3), c(0.1, 0.2, 0.3), col = "red")
    points(0.4, 0.4, col = "blue")
    segments(0, 0, c(0.5, 0.6), 1, lty = 2)
    text(c(0.2, 0.8), 0.5, c("a", "b"))
  }

  x <- xml2::read_xml(ugd_render_inline(draw(), as = "svg"))
  circles <- xml2::xml_find_all(x, ".//d1:circle")
  expect_length(circles, 4)
  # the first three share a group, the fourth has its own style
  expect_equal(xml2::xml_attr(circles, "style")[1:3], rep(NA_character_, 3))
  expect_equal(style_attr(circles, "stroke"), c(rep("#FF0000", 3), "#0000FF"))
  group <- xml2::xml_parent(circles[[1]])
  expect_equal(xml2::xml_name(group), "g")
  expect_length(xml2::xml_children(group), 3)
  lines <- xml2::xml_find_all(x, ".//d1:line")
  expect_equal(xml2::xml_attr(lines, "style"), rep(NA_character_, 2))
  expect_match(style_attr(lines, "stroke-dasharray"), "^3[.]00, 3[.]00$")
  # text keeps its own style
  expect_false(anyNA(xml2::xml_attr(xml2::xml_find_all(x, ".//d1:text"), "style")))
  # shapes inherit exactly the properties their group sets
  expect_equal(xml2::xml_attr(group, "class"), "iw is")
  expect_equal(xml2::xml_attr(xml2::xml_parent(lines[[1]]), "class"), "iw id")
  style <- xml2::xml_text(xml2::xml_find_first(x, "//d1:style"))
  expect_match(style, "[.]httpgd [.]is > [*] [{] stroke: inherit; [}]")
  expect_match(style, "[.]httpgd circle [{]")

  x <- xml2::read_xml(ugd_render_inline(draw(), as = "svgp"))
  circles <- xml2::xml_find_all(x, ".//d1:circle")
  expect_equal(xml2::xml_attr(circles, "stroke"), c(rep(NA, 3), "#0000FF"))
  group <- xml2::xml_parent(circles[[1]])
  expect_equal(xml2::xml_attr(group, "stroke"), "#FF0000")
  expect_equal(xml2::xml_attr(group, "fill"), "none")
  expect_length(xml2::xml_children(group), 3)
})
