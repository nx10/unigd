# Glyph runs: the glyph() device callback (R >= 4.3, grid::grid.glyph()).

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

types <- function(dcs) vapply(dcs, function(d) d$type, "")

glyph_font_file <- function() {
  fontquiver::font("Liberation", "Sans", "Regular")$ttf
}

# A glyph run of `txt` in Liberation Sans, laid out with the advances
# (no shaping), with its left baseline at the origin.
glyph_run <- function(txt = "Glyphs", size = 24, col = NA, rot = 0,
                      file = glyph_font_file(), family = "Liberation Sans") {
  chars <- strsplit(txt, "")[[1]]
  gi <- systemfonts::glyph_info(chars, path = file, index = 0L, size = size)
  x <- cumsum(c(0, utils::head(gi$x_advance, -1)))
  args <- list(
    gi$index, x, rep(0, length(x)), 1L, size,
    grDevices::glyphFontList(grDevices::glyphFont(file, 0L, family, 400, "normal")),
    grDevices::glyphWidth(sum(gi$x_advance)), grDevices::glyphHeight(size),
    col = col
  )
  # glyphInfo() has rot since R 4.4
  if (rot != 0) args$rot <- rot
  do.call(grDevices::glyphInfo, args)
}

has_glyph_rotation <- function() "rot" %in% names(formals(grDevices::glyphInfo))

# PNG output can be read.
has_png <- function() {
  "png" %in% ugd_renderers()$id && requireNamespace("png", quietly = TRUE)
}

glyph_ids <- function(txt, file = glyph_font_file()) {
  systemfonts::glyph_info(strsplit(txt, "")[[1]], path = file, index = 0L)$index
}

# Number of pixels darker than `level` in a PNG of the current page, and their
# bounding box (device units at zoom 1).
ink <- function(level = 0.5, zoom = 2) {
  size <- dev.size("in") * 72
  img <- png::readPNG(ugd_render(as = "png", width = size[1] * zoom,
                                 height = size[2] * zoom, zoom = zoom))
  lum <- (img[, , 1] + img[, , 2] + img[, , 3]) / 3
  if (dim(img)[3] == 4) {
    lum[img[, , 4] < 0.5] <- 1
  }
  dark <- which(lum < level, arr.ind = TRUE)
  if (nrow(dark) == 0) {
    return(list(n = 0))
  }
  list(n = nrow(dark), x0 = min(dark[, 2]) / zoom, x1 = max(dark[, 2]) / zoom,
       y0 = min(dark[, 1]) / zoom, y1 = max(dark[, 1]) / zoom)
}

test_that("the device reports glyph support", {
  ugd()
  on.exit(dev.off())
  expect_true(dev.capabilities()$glyphs)
})

test_that("glyph runs are drawn, not dropped (unigd 0.2.0 drew nothing)", {
  skip_if_not_installed("fontquiver")
  skip_if_not_installed("jsonlite")
  skip_if_not_installed("xml2")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.glyph(glyph_run("Glyphs"))
  expect_equal(types(json_doc()$draw_calls), "glyphs")
  svg <- xml2::read_xml(ugd_render(as = "svg"))
  paths <- xml2::xml_find_all(svg, "//*[local-name()='path']")
  expect_length(paths, 1)
  expect_gt(nchar(xml2::xml_attr(paths[[1]], "d")), 100)
  if (has_png()) {
    expect_gt(ink()$n, 100)
  }
})

test_that("a glyph run records its font, size, colour, rotation, IDs and positions", {
  skip_if_not_installed("fontquiver")
  skip_if_not_installed("jsonlite")
  skip_if_not(has_glyph_rotation(), "glyphInfo() has no rot before R 4.4")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  info <- glyph_run("AVA", size = 30, col = "#FF000080", rot = 20)
  grid::grid.glyph(info, x = 0.25, y = 0.5, hjust = 0, vjust = 0)
  dc <- json_doc()$draw_calls[[1]]
  expect_equal(dc$type, "glyphs")
  expect_equal(dc$col, "#FF000080")
  expect_equal(dc$size, 30)
  expect_equal(dc$rot, 20)
  expect_equal(normalizePath(dc$font$file), normalizePath(glyph_font_file()))
  expect_equal(dc$font$index, 0L)
  expect_equal(dc$font$family, "Liberation Sans")
  expect_equal(dc$font$weight, 400)
  expect_equal(dc$font$style, "normal")
  expect_equal(vapply(dc$glyphs, function(g) g$id, 0), glyph_ids("AVA"))
  x <- vapply(dc$glyphs, function(g) g$x, 0)
  y <- vapply(dc$glyphs, function(g) g$y, 0)
  # device units are bigpts: the origins as glyphInfo() gave them
  expect_equal(x - x[1], info$glyphs$x - info$glyphs$x[1], tolerance = 0.01)
  expect_equal(x[1], 75, tolerance = 0.01)
  expect_equal(y, rep(50, 3), tolerance = 0.01)
})

test_that("glyph runs are drawn where R puts them in the Cairo renderers", {
  skip_if_not_installed("fontquiver")
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.glyph(glyph_run("HH", size = 40), x = 0.5, y = 0.5, hjust = 0, vjust = 0)
  i <- ink()
  # "HH": the cap height (0.688 em) above the baseline at (150, 50), from the left
  # bearing to the width of two glyphs
  expect_equal(i$y1, 50, tolerance = 1.5 / 50)
  expect_equal(i$y0, 50 - 0.688 * 40, tolerance = 1 / 22)
  expect_gt(i$x0, 150)
  expect_lt(i$x0, 156)
  expect_lt(i$x1, 150 + 2 * 0.722 * 40)

  # rotated a quarter turn: each glyph stands on its left side, above its
  # origin
  skip_if_not(has_glyph_rotation(), "glyphInfo() has no rot before R 4.4")
  grid::grid.newpage()
  grid::grid.glyph(glyph_run("H", size = 40, rot = 90), x = 0.5, y = 0.5, hjust = 0,
                   vjust = 0)
  i <- ink()
  expect_equal(i$x1, 150, tolerance = 1.5 / 150)
  expect_lt(i$y1, 50)
  expect_gt(i$y0, 50 - 0.722 * 40 - 2)
})

test_that("a glyph run in a transparent colour draws nothing", {
  skip_if_not_installed("fontquiver")
  skip_if_not(has_png())
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.glyph(glyph_run("HH", size = 40, col = "transparent"))
  expect_equal(ink()$n, 0)
})

test_that("SVG output draws glyph outlines as paths in the glyph colour", {
  skip_if_not_installed("fontquiver")
  skip_if_not_installed("xml2")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.glyph(glyph_run("Ab", col = "#0000FF80"))
  grid::grid.glyph(glyph_run("Ab", col = "transparent"))
  # a space has no outline
  grid::grid.glyph(glyph_run(" "))
  for (as in c("svg", "svgp")) {
    svg <- xml2::read_xml(ugd_render(as = as))
    paths <- xml2::xml_find_all(svg, "//*[local-name()='path']")
    expect_length(paths, 1)
    d <- xml2::xml_attr(paths[[1]], "d")
    # two glyphs: "A" with 2 contours, "b" with 2
    expect_equal(lengths(regmatches(d, gregexpr("M", d))), 4)
    expect_match(d, "Q")
    style <- paste(xml2::xml_attr(paths[[1]], "style"), xml2::xml_attr(paths[[1]], "fill"),
                   xml2::xml_attr(paths[[1]], "fill-opacity"), xml2::xml_attr(paths[[1]], "stroke"))
    expect_match(style, "#0000FF")
    expect_match(style, "(: | )[.]5( |;|$)")
    expect_match(style, "none")
  }
})

test_that("TikZ fills glyph outlines and the strings renderer lists no text", {
  skip_if_not_installed("fontquiver")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.glyph(glyph_run("Ob", col = "red"))
  tikz <- ugd_render(as = "tikz")
  expect_match(tikz, "\\fill[fill={rgb,255:red,255; green,0; blue,0},draw=none]",
               fixed = TRUE)
  expect_match(tikz, ".. controls", fixed = TRUE)
  expect_match(tikz, "-- cycle;", fixed = TRUE)
  expect_equal(ugd_render(as = "strings"), "")
  expect_equal(jsonlite::fromJSON(ugd_render(as = "meta"))$draw_calls, 1)
})

test_that("glyph runs survive replays, snapshots and removal of other pages", {
  skip_if_not_installed("fontquiver")
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.glyph(glyph_run("One"), x = 0.5, y = 0.5)
  first <- json_doc()$draw_calls[[1]]
  grid::grid.newpage()
  grid::grid.rect()
  # a resize replays the first page: the run is drawn again at its new place
  doc <- json_doc(page = 1, width = 600, height = 200)
  expect_equal(types(doc$draw_calls), "glyphs")
  dc <- doc$draw_calls[[1]]
  expect_equal(vapply(dc$glyphs, function(g) g$id, 0),
               vapply(first$glyphs, function(g) g$id, 0))
  expect_equal(dc$glyphs[[1]]$x - first$glyphs[[1]]$x, 150, tolerance = 0.01)
  # the stored page keeps it after the newest page is removed
  ugd_remove(page = 2)
  expect_equal(types(json_doc(page = 1)$draw_calls), "glyphs")
  ugd_render(as = "svg", page = 1, width = 400, height = 100)
  expect_match(ugd_render(as = "svg", page = 1), "<path d=\"M", fixed = TRUE)
})

test_that("glyph runs are drawn in groups, masks and tiling patterns", {
  skip_if_not_installed("fontquiver")
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  g <- grid::glyphGrob(glyph_run("G"))
  grid::grid.group(g, "multiply", grid::rectGrob(gp = grid::gpar(fill = "gold")))
  grid::pushViewport(grid::viewport(mask = g))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::popViewport()
  grid::grid.rect(gp = grid::gpar(fill = grid::pattern(g, width = 0.2, height = 0.5,
                                                       extend = "repeat")))
  doc <- json_doc()
  expect_equal(types(doc$groups[[1]]$source$draw_calls), "glyphs")
  expect_equal(types(doc$masks[[1]]$draw_calls), "glyphs")
  expect_equal(types(doc$patterns[[1]]$draw_calls), "glyphs")
  # masked and clipped like other draw calls
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(), width = 0.5, clip = "on"))
  grid::grid.glyph(glyph_run("M"))
  doc <- json_doc()
  dc <- doc$draw_calls[[1]]
  expect_equal(dc$mask, 0L)
  expect_equal(doc$clips[[dc$clip_id + 1]]$w, 150)
})

test_that("glyphs in a group are composited with its operator, as by R's Cairo device", {
  skip_if_not_installed("fontquiver")
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.group(grid::glyphGrob(glyph_run("HHHH", size = 60, col = "#2060C0")), "multiply",
                   grid::rectGrob(gp = grid::gpar(fill = "gold", col = NA)))
  img <- png::readPNG(ugd_render(as = "png"))
  px <- matrix(img[, , 1:3], ncol = 3)
  # blue (#2060C0) multiplied with gold (#FFD700): #205100, dark green
  green <- abs(px[, 1] - 0x20 / 255) < 0.03 & abs(px[, 2] - 0x51 / 255) < 0.03 &
    px[, 3] < 0.03
  expect_gt(sum(green), 500)
  # no pure blue left
  expect_equal(sum(px[, 3] > 0.7 & px[, 1] < 0.2), 0)
})

test_that("glyph outlines add to clipping paths and stroked and filled paths", {
  skip_if_not_installed("fontquiver")
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(clip = grid::glyphGrob(glyph_run("O", size = 60))))
  grid::grid.rect(gp = grid::gpar(fill = "orange"))
  grid::popViewport()
  grid::grid.fillStroke(grid::glyphGrob(glyph_run("O", size = 60)),
                        gp = grid::gpar(fill = "gold"))
  doc <- json_doc()
  # "O": an outer and an inner contour, as polygons
  outlines <- doc$clips[[2]]$path$outlines
  expect_equal(vapply(outlines, function(o) o$type, ""), c("polygon", "polygon"))
  expect_gt(length(outlines[[1]]$points), 20)
  sf <- Filter(function(d) d$type == "stroke_fill", doc$draw_calls)[[1]]
  expect_length(sf$path$outlines, 2)
  # the polygons follow the curves closely (within 0.05 bigpts of the
  # outline): the outer contour of "O" is about 0.7 em wide
  pts <- vapply(outlines[[1]]$points, unlist, c(0, 0))
  expect_equal(diff(range(pts[1, ])), 0.68 * 60, tolerance = 0.05)
  if (has_png()) {
    # the rect is clipped to the glyph: ink only within its box
    grid::grid.newpage()
    grid::pushViewport(grid::viewport(clip = grid::glyphGrob(glyph_run("O", size = 60))))
    grid::grid.rect(gp = grid::gpar(fill = "black"))
    i <- ink()
    expect_gt(i$n, 100)
    expect_lt(i$x1 - i$x0, 0.75 * 60)
  }
})

test_that("a font that can not be loaded warns and draws nothing", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  missing <- file.path(tempdir(), "no-such-font.ttf")
  info <- grDevices::glyphInfo(
    c(1L, 2L), c(0, 10), c(0, 0), 1L, 12,
    grDevices::glyphFontList(grDevices::glyphFont(missing, 0L, "sans", 400, "normal")),
    grDevices::glyphWidth(20), grDevices::glyphHeight(12)
  )
  expect_warning(grid::grid.glyph(info), "no-such-font.ttf")
  dc <- json_doc()$draw_calls
  expect_equal(types(dc), "glyphs")
  expect_false(grepl("<path", ugd_render(as = "svg"), fixed = TRUE))
  if (has_png()) {
    expect_equal(ink()$n, 0)
  }
})

test_that("a font path too long for systemfonts warns and draws nothing", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  # R passes up to 500 bytes; PATH_MAX is 260 on Windows
  long <- file.path(tempdir(), paste0(strrep("a", 380), ".ttf"))
  info <- grDevices::glyphInfo(
    1L, 0, 0, 1L, 12,
    grDevices::glyphFontList(grDevices::glyphFont(long, 0L, "sans", 400, "normal",
                                                  PSname = "a")),
    grDevices::glyphWidth(10), grDevices::glyphHeight(12)
  )
  expect_warning(grid::grid.glyph(info),
                 if (.Platform$OS.type == "windows") "too long" else "not found")
  dc <- json_doc()$draw_calls
  expect_equal(dc[[1]]$font$file, long)
  expect_false(grepl("<path", ugd_render(as = "svg"), fixed = TRUE))
})

test_that("Cairo bounds glyphs with unknown or empty outlines by twice their size", {
  box <- unigd_test_glyph_run_box_("point")
  skip_if(length(box) == 0, "no Cairo")
  expect_equal(box, c(95, 195, 105, 205))
  # empty outlines (e.g. COLRv1 base glyphs) can still be drawn by FreeType
  expect_equal(unigd_test_glyph_run_box_("empty"), c(80, 180, 120, 220))
  expect_equal(unigd_test_glyph_run_box_("null"), c(80, 180, 120, 220))
})

test_that("Cairo does not hold font files open or keep stale or failed fonts", {
  skip_if_not_installed("fontquiver")
  skip_if_not(has_png())
  file <- tempfile(fileext = ".ttf")
  on.exit(unlink(file), add = TRUE)
  sans <- glyph_font_file()
  mono <- fontquiver::font("Liberation", "Mono", "Regular")$ttf
  # the glyphs of "WWW" in Liberation Sans, from `file`
  run <- glyph_run("WWW", size = 40)
  info <- grDevices::glyphInfo(
    run$glyphs$id, run$glyphs$x, run$glyphs$y, 1L, 40,
    grDevices::glyphFontList(grDevices::glyphFont(file, 0L, "Liberation Sans", 400,
                                                  "normal")),
    run$width, run$height
  )
  draw <- function() {
    ugd(width = 300, height = 100)
    grid::grid.newpage()
    suppressWarnings(grid::grid.glyph(info, x = 0.1, y = 0.3, hjust = 0, vjust = 0))
    i <- ink()
    dev.off()
    i
  }
  # not there yet: nothing drawn, and the failure is not remembered
  expect_equal(draw()$n, 0)
  file.copy(sans, file)
  i_sans <- draw()
  expect_gt(i_sans$n, 100)
  # not held open (Windows can not remove open files)
  expect_true(file.remove(file))
  # a new font at the same path is drawn from the new file (systemfonts keeps
  # the outlines of the old one)
  skip_if_not(unigd_test_cairo_ft_glyphs_(), "Cairo draws glyph outlines")
  file.copy(mono, file)
  i_mono <- draw()
  expect_gt(i_mono$n, 100)
  expect_false(isTRUE(all.equal(i_sans, i_mono)))
})

test_that("plots without glyphs write no glyph output", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot(1:3)
  expect_false(any(types(json_doc()$draw_calls) == "glyphs"))
})

test_that("bitmap glyphs (colour emoji without outlines) are drawn as images", {
  skip_if_not_installed("jsonlite")
  skip_if_not_installed("xml2")
  fonts <- systemfonts::system_fonts()
  emoji <- fonts$path[basename(fonts$path) == "NotoColorEmoji.ttf"]
  skip_if(length(emoji) == 0, "no bitmap emoji font")
  # older versions overrun their buffer for colour bitmaps
  skip_if(packageVersion("systemfonts") < "1.3.3", "systemfonts < 1.3.3")
  ugd(width = 300, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  id <- systemfonts::glyph_info("\U0001F600", path = emoji[1], index = 0L)$index
  info <- grDevices::glyphInfo(
    id, 0, 0, 1L, 30,
    grDevices::glyphFontList(grDevices::glyphFont(emoji[1], 0L, "Noto Color Emoji", 400,
                                                  "normal")),
    grDevices::glyphWidth(30), grDevices::glyphHeight(30)
  )
  grid::grid.glyph(info)
  svg <- xml2::read_xml(ugd_render(as = "svg"))
  images <- xml2::xml_find_all(svg, "//*[local-name()='image']")
  expect_length(images, 1)
  # plot stats count it as a raster
  stats <- jsonlite::fromJSON(ugd_render(as = "meta"))$stats
  expect_equal(stats$rasters, 1)
  expect_gt(stats$raster_pixels, 0)
  # about the size of the glyph
  expect_equal(as.numeric(xml2::xml_attr(images[[1]], "width")), 30, tolerance = 0.3)
  if (has_png()) {
    img <- png::readPNG(ugd_render(as = "png"))
    # colour: red and blue differ somewhere
    expect_gt(max(abs(img[, , 1] - img[, , 3])), 0.3)
    # also through a mask (bounded by the glyphs' ink, not their outlines)
    grid::grid.newpage()
    grid::pushViewport(grid::viewport(mask = grid::rectGrob(gp = grid::gpar(fill = "black"))))
    grid::grid.glyph(info)
    img <- png::readPNG(ugd_render(as = "png"))
    expect_gt(max(abs(img[, , 1] - img[, , 3])), 0.3)
  }
})
