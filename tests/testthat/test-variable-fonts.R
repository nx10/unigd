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

# x range of the outline of a run in SVG output.
svg_width <- function() {
  svg <- xml2::read_xml(ugd_render(as = "svg"))
  d <- xml2::xml_attr(xml2::xml_find_first(svg, "//*[local-name()='path']"), "d")
  v <- as.numeric(regmatches(d, gregexpr("-?[0-9.]+", d))[[1]])
  diff(range(v[c(TRUE, FALSE)]))
}

dark_pixels <- function() {
  img <- png::readPNG(ugd_render(as = "png"))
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

test_that("the weight axis changes the glyphs in SVG and Cairo output", {
  skip_without_variable_fonts()
  skip_if_not_installed("xml2")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  draw_run(weight_run("l", 200))
  light_svg <- svg_width()
  draw_run(weight_run("l", 800))
  heavy_svg <- svg_width()
  # the stem of "l" is much wider at 800
  expect_gt(heavy_svg, 1.8 * light_svg)
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  draw_run(weight_run("llll", 200))
  light <- dark_pixels()
  draw_run(weight_run("llll", 800))
  heavy <- dark_pixels()
  expect_gt(heavy, 1.8 * light)
})

test_that("variable font axes apply to glyph outlines in clipping paths", {
  skip_without_variable_fonts()
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  width <- function(wght) {
    grid::grid.newpage()
    grid::pushViewport(grid::viewport(clip = grid::glyphGrob(weight_run("l", wght))))
    grid::grid.rect(gp = grid::gpar(fill = "black"))
    pts <- json_doc()$clips[[2]]$path$outlines[[1]]$points
    diff(range(vapply(pts, function(p) p[[1]], 0)))
  }
  expect_gt(width(800), 1.8 * width(200))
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
  # without axes, the font is embedded
  grid::grid.newpage()
  file <- variable_font()
  info <- grDevices::glyphInfo(
    systemfonts::glyph_info("W", path = file, index = 0L)$index, 0, 0, 1L, 30,
    grDevices::glyphFontList(grDevices::glyphFont(file, 0L, "Variable", 400, "normal")),
    grDevices::glyphWidth(30), grDevices::glyphHeight(30))
  grid::grid.glyph(info)
  expect_gt(length(grepRaw("/FontFile", ugd_render(as = "pdf"), all = TRUE)), 0)
})
