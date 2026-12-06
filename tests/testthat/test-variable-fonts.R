# Variable fonts: axes of glyph run fonts (R >= 4.6, glyphFont(variations =)).

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

# A variable font with a weight axis, or NULL.
variable_font <- function() {
  f <- systemfonts::system_fonts()
  f <- f[f$variable, ]
  hit <- f$path[tolower(basename(f$path)) %in% c("intervariable.ttf", "bahnschrift.ttf")]
  if (length(hit)) hit[1] else NULL
}

skip_without_variable_fonts <- function() {
  skip_if(getRversion() < "4.6.0", "variable fonts need R >= 4.6")
  skip_if(is.null(variable_font()), "no variable font with a weight axis")
}

# A run of `txt` in `file` with the weight axis at `wght`, its left baseline
# at the origin.
weight_run <- function(txt, wght, file = variable_font(), size = 40) {
  chars <- strsplit(txt, "")[[1]]
  gi <- systemfonts::glyph_info(chars, path = file, index = 0L, size = size)
  x <- cumsum(c(0, utils::head(gi$x_advance, -1)))
  font <- grDevices::glyphFont(file, 0L, "Variable", 400, "normal",
                               variations = grDevices::glyphFontVariation(wght = wght))
  grDevices::glyphInfo(gi$index, x, rep(0, length(x)), 1L, size,
                       grDevices::glyphFontList(font), grDevices::glyphWidth(sum(gi$x_advance)),
                       grDevices::glyphHeight(size))
}

draw_run <- function(info) {
  grid::grid.newpage()
  grid::grid.glyph(info, x = 0.1, y = 0.3, hjust = 0, vjust = 0)
}

# Area enclosed by polygons (bigpts^2), each a matrix of x and y columns.
poly_area <- function(polys) {
  sum(vapply(polys, function(p) {
    x <- p[, 1]
    y <- p[, 2]
    abs(sum(x * c(y[-1], y[1]) - c(x[-1], x[1]) * y)) / 2
  }, 0))
}

# Area of the glyph "H" at weight `wght` as systemfonts outlines it.
expected_area <- function(wght, file = variable_font(), size = 40) {
  id <- systemfonts::glyph_info("H", path = file, index = 0L)$index
  o <- systemfonts::glyph_outline(id, file, 0L, size = size, tolerance = 0.01,
                                  variation = systemfonts::font_variation(weight = wght))
  poly_area(lapply(split(o, o$contour), function(c) cbind(c$x, c$y)))
}

svg_path <- function() {
  svg <- xml2::read_xml(ugd_render(as = "svg"))
  xml2::xml_attr(xml2::xml_find_first(svg, "//*[local-name()='path']"), "d")
}

dark_pixels <- function() {
  img <- png::readPNG(ugd_render(as = "png", width = 600, height = 200, zoom = 2))
  sum((img[, , 1] + img[, , 2] + img[, , 3]) / 3 < 0.5)
}

test_that("the device reports variable font support", {
  skip_if(getRversion() < "4.6.0", "variable fonts need R >= 4.6")
  ugd()
  on.exit(dev.off())
  expect_true(dev.capabilities()$variableFonts)
})

test_that("the axes of a glyph run's font are recorded", {
  skip_without_variable_fonts()
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.glyph(weight_run("Wide", 800))
  font <- json_doc()$draw_calls[[1]]$font
  expect_equal(font$variations, list(wght = 800L))
  # without axes, no variations field
  grid::grid.newpage()
  file <- variable_font()
  info <- grDevices::glyphInfo(
    1L, 0, 0, 1L, 12,
    grDevices::glyphFontList(grDevices::glyphFont(file, 0L, "Variable", 400, "normal")),
    grDevices::glyphWidth(10), grDevices::glyphHeight(12))
  grid::grid.glyph(info)
  expect_null(json_doc()$draw_calls[[1]]$font$variations)
})

test_that("axes given twice keep the last value, and values are finite and in range", {
  skip_without_variable_fonts()
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  file <- variable_font()
  vars <- suppressWarnings(
    grDevices::glyphFontVariation(wght = 300, slnt = 1e20, wdth = Inf, wght = 700)
  )
  info <- grDevices::glyphInfo(
    systemfonts::glyph_info("W", path = file, index = 0L)$index, 0, 0, 1L, 30,
    grDevices::glyphFontList(grDevices::glyphFont(file, 0L, "Variable", 400, "normal",
                                                  variations = vars)),
    grDevices::glyphWidth(30), grDevices::glyphHeight(30))
  grid::grid.glyph(info, x = 0.1, y = 0.3, hjust = 0, vjust = 0)
  v <- json_doc()$draw_calls[[1]]$font$variations
  expect_equal(names(v), c("wght", "slnt"))
  expect_equal(v$wght, 700)
  # the largest 16.16 value
  expect_equal(v$slnt, 32768, tolerance = 1e-6)
  if ("png" %in% ugd_renderers()$id) {
    expect_type(ugd_render(as = "png"), "raw")
  }
})

test_that("the weight axis applies to glyph outlines in clipping paths and SVG", {
  skip_without_variable_fonts()
  skip_if_not_installed("jsonlite")
  skip_if_not_installed("xml2")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  # the clip-path polygons enclose the area systemfonts gives at the axes
  area <- function(wght) {
    grid::grid.newpage()
    grid::pushViewport(grid::viewport(clip = grid::glyphGrob(weight_run("H", wght))))
    grid::grid.rect(gp = grid::gpar(fill = "black"))
    outlines <- json_doc()$clips[[2]]$path$outlines
    poly_area(lapply(outlines, function(o) do.call(rbind, lapply(o$points, unlist))))
  }
  light <- area(200)
  heavy <- area(800)
  expect_equal(light, expected_area(200), tolerance = 0.03)
  expect_equal(heavy, expected_area(800), tolerance = 0.03)
  expect_gt(heavy, 1.3 * light)
  # SVG draws the same outlines
  draw_run(weight_run("H", 200))
  light_svg <- svg_path()
  draw_run(weight_run("H", 800))
  expect_false(identical(svg_path(), light_svg))
})

test_that("the weight axis applies in Cairo output", {
  skip_without_variable_fonts()
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  draw_run(weight_run("HHHH", 200))
  light <- dark_pixels()
  draw_run(weight_run("HHHH", 800))
  heavy <- dark_pixels()
  # about the ratio of the outline areas
  expect_equal(heavy / light, expected_area(800) / expected_area(200), tolerance = 0.15)
})

test_that("PDF output draws runs with axes from their outlines", {
  skip_without_variable_fonts()
  skip_if_not("pdf" %in% ugd_renderers()$id)
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  # Cairo would embed one instance of the font for all runs
  draw_run(weight_run("Wide", 800))
  pdf <- ugd_render(as = "pdf")
  expect_length(grepRaw("/FontFile", pdf, all = TRUE), 0)
  # without axes, the font is embedded (if drawn from the font file)
  skip_if_not(unigd_test_cairo_ft_glyphs_(), "Cairo draws glyph outlines")
  grid::grid.newpage()
  file <- variable_font()
  info <- grDevices::glyphInfo(
    systemfonts::glyph_info("W", path = file, index = 0L)$index, 0, 0, 1L, 30,
    grDevices::glyphFontList(grDevices::glyphFont(file, 0L, "Variable", 400, "normal")),
    grDevices::glyphWidth(30), grDevices::glyphHeight(30))
  grid::grid.glyph(info)
  expect_gt(length(grepRaw("/FontFile", ugd_render(as = "pdf"), all = TRUE)), 0)
})
