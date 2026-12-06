skip_if_not_installed("jsonlite")

render_as <- function(as, code, ...) {
  ugd_render_inline(code, as = as, width = 300, height = 200, ...)
}

test_that("PNG and TIFF output start with their file signatures", {
  if ("png" %in% ugd_renderers()$id) {
    expect_identical(render_as("png", plot(1))[1:8],
                     as.raw(c(0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A)))
  }
  if ("tiff" %in% ugd_renderers()$id) {
    # little or big endian
    expect_true(list(render_as("tiff", plot(1))[1:4]) %in%
                  list(as.raw(c(0x49, 0x49, 0x2A, 0x00)), as.raw(c(0x4D, 0x4D, 0x00, 0x2A))))
  }
})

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

test_that("Cairo renderers stroke dashed curves", {
  # Crashed webR's Cairo, see flatten_dashed_curves() in renderer_cairo.cpp.
  for (r in intersect(c("png", "pdf", "ps", "tiff"), ugd_renderers()$id)) {
    out <- render_as(r, {
      grid::grid.circle(0.5, 0.5, r = 0.3, gp = grid::gpar(col = "red", lty = "dashed"))
      symbols(0.5, 0.5, circles = 0.2, inches = FALSE, lty = 3)
    })
    expect_gt(length(out), 0)
  }
  if ("png" %in% ugd_renderers()$id && requireNamespace("png", quietly = TRUE)) {
    px <- png::readPNG(render_as("png", {
      grid::grid.circle(0.5, 0.5, r = 0.4, gp = grid::gpar(col = "red", lwd = 4, lty = "dashed"))
    }))
    # Dashes all around the circle, nothing at its centre.
    red <- px[, , 1] > 0.8 & px[, , 2] < 0.3
    expect_true(all(c(sum(red[1:100, 1:150]), sum(red[1:100, 151:300]),
                      sum(red[101:200, 1:150]), sum(red[101:200, 151:300])) > 20))
    expect_false(any(red[90:110, 140:160]))
  }
})

test_that("SVG escapes font family and stays well-formed", {
  skip_if_not_installed("xml2")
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
  skip_if_not_installed("xml2")
  s <- render_as("svgp", plot.new(), bg = "transparent")
  bg <- xml2::xml_find_first(xml2::read_xml(s), "/d1:svg/d1:rect")
  expect_equal(xml2::xml_attr(bg, "fill"), "none")
  s <- render_as("svgp", plot.new(), bg = "#FF000080")
  bg <- xml2::xml_find_first(xml2::read_xml(s), "/d1:svg/d1:rect")
  expect_equal(xml2::xml_attr(bg, "fill"), "#FF0000")
  expect_equal(xml2::xml_attr(bg, "fill-opacity"), ".5")
})

test_that("SVG dash lengths are in points", {
  skip_if_not_installed("xml2")
  s <- render_as("svgp", {
    plot.new()
    lines(c(0, 1), c(0.5, 0.5), lty = "dashed", lwd = 2)
  })
  line <- xml2::xml_find_first(xml2::read_xml(s), "//d1:polyline")
  # 4 units of lwd 2 at 1/96 in, in 1/72 in
  expect_equal(xml2::xml_attr(line, "stroke-dasharray"), "6, 6")
})

special_text <- "q\"uote \\ back <&> a~b^c\\d"

test_that("JSON output is valid and escapes strings", {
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
  s <- render_as("meta", {
    plot.new()
    lines(c(0, 1), c(0, 1))
  })
  doc <- jsonlite::fromJSON(s)
  expect_true(all(c("id", "w", "h", "scale", "clips", "draw_calls") %in% names(doc)))
  expect_equal(doc$draw_calls, 1)
})

tikz_lines <- function(code, ...) {
  strsplit(render_as("tikz", code, ...), "\n", fixed = TRUE)[[1]]
}

test_that("TikZ uses big points and round caps and joins by default", {
  s <- tikz_lines({
    plot.new()
    lines(c(0, 1), c(0.5, 0.5))
    lines(c(0, 1), c(0.2, 0.2), lend = "butt", ljoin = "mitre")
  })
  expect_match(s[1], "x=1bp,y=-1bp", fixed = TRUE)
  expect_match(s[1], "line cap=round,line join=round", fixed = TRUE)
  draws <- grep("^\\\\draw\\[line width", s, value = TRUE)
  expect_false(any(grepl("line cap=round|line join=round", draws)))
  expect_true(any(grepl("line cap=butt,line join=miter", draws, fixed = TRUE)))
})

test_that("TikZ escapes special characters", {
  s <- render_as("tikz", {
    plot.new()
    text(0.5, 0.5, "a~b^c\\d")
  })
  expect_match(s, "a\\textasciitilde{}b\\textasciicircum{}c\\textbackslash{}d",
               fixed = TRUE)
})

test_that("TikZ keeps negative rotation", {
  s <- render_as("tikz", {
    plot.new()
    text(0.5, 0.5, "a", srt = -45)
  })
  expect_equal(nums(regmatches(s, regexpr(paste0("rotate=", num_re), s))), -45)
})

test_that("TikZ stroke alpha is draw opacity", {
  s <- render_as("tikz", {
    plot.new()
    lines(c(0, 1), c(0.5, 0.5), col = "#FF000080")
  })
  expect_equal(nums(regmatches(s, regexpr(paste0("draw opacity=", num_re), s))), 0.5,
               tolerance = 0.01)
  expect_false(grepl("fill opacity", s, fixed = TRUE))
})

test_that("TikZ paths use the fill rule", {
  s <- render_as("tikz", {
    plot.new()
    polypath(c(0.1, 0.9, 0.9, 0.1, NA, 0.3, 0.7, 0.7, 0.3),
             c(0.1, 0.1, 0.9, 0.9, NA, 0.3, 0.3, 0.7, 0.7),
             col = "red", rule = "evenodd")
  })
  expect_match(s, "\\draw[even odd rule,", fixed = TRUE)
})

test_that("TikZ dash lengths scale with lwd", {
  s <- render_as("tikz", {
    plot.new()
    lines(c(0, 1), c(0.5, 0.5), lty = "dashed", lwd = 2)
  })
  dash <- regmatches(s, regexpr("dash pattern=on [^],]*", s))
  expect_equal(gsub(num_re, "#", dash), "dash pattern=on #bp off #bp")
  expect_equal(nums(dash), c(6, 6))
})

test_that("SVG rasters rotate about their bottom-left corner", {
  skip_if_not_installed("xml2")
  for (as in c("svg", "svgp")) {
    s <- render_as(as, {
      plot.new()
      rasterImage(as.raster(matrix(c("red", "blue"), 1)), 0.2, 0.2, 0.4, 0.5,
                  angle = 30)
    })
    img <- xml2::xml_find_first(xml2::read_xml(s), "//d1:image")
    a <- vapply(c("x", "y", "height"), function(n) as.numeric(xml2::xml_attr(img, n)), 0)
    pivot <- sprintf("rotate(-30,%s,%s)", round(a[1], 2), round(a[2] + a[3], 2))
    expect_match(xml2::xml_attr(img, "transform"), pivot, fixed = TRUE)
  }
})

test_that("Cairo renderers draw rasters wider than 32767 pixels", {
  skip_if_not("png" %in% ugd_renderers()$id)
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  wide <- as.raster(matrix(rep(c("red", "blue"), 20000), nrow = 1))
  rasterImage(wide, 0, 0, 1, 1, interpolate = FALSE)
  for (as in intersect(c("png", "pdf", "tiff"), ugd_renderers()$id)) {
    expect_gt(length(ugd_render(as = as, width = 300, height = 200)), 0)
  }
})

test_that("glyphs a user font file has are not replaced by a fallback", {
  skip_if_not_installed("fontquiver")
  fonts <- fontquiver::font_families("Bitstream Vera")
  file <- fonts$sans$plain$ttf
  s <- "\u00E9\u00E8\u00EA\u00F1\u00FC"
  ugd(width = 300, height = 200, user_fonts = fonts)
  on.exit(dev.off())
  plot.new()
  got <- strwidth(s, units = "inches", family = "sans", cex = 2)
  ref <- systemfonts::string_width(s, path = file, index = 0L, size = 24, res = 1e4,
                                   include_bearing = TRUE) / 1e4
  expect_equal(got, ref, tolerance = 1e-3)
})

test_that("text with fallback glyphs is measured as it is drawn", {
  skip_if_not_installed("png")
  # Pixel output depends on the fonts installed on the machine; CRAN machines vary.
  skip_on_cran()
  skip_if_not("png" %in% ugd_renderers()$id)
  s <- strrep("\u65E5", 8)
  main <- systemfonts::font_info("sans")$path[1]
  fb <- systemfonts::font_fallback(s, family = "sans")
  skip_if(normalizePath(fb$path[1]) == normalizePath(main), "no fallback font")
  ugd(width = 400, height = 100)
  on.exit(dev.off())
  par(mar = c(0, 0, 0, 0))
  plot.new()
  plot.window(c(0, 400), c(0, 100), xaxs = "i", yaxs = "i")
  text(20, 50, s, adj = c(0, 0.5), cex = 2)
  w <- strwidth(s, cex = 2)
  img <- png::readPNG(ugd_render(as = "png", width = 400, height = 100))
  alpha <- if (dim(img)[3] == 4) img[, , 4] else 1 - img[, , 1]
  ink <- which(colSums(alpha > 0.5) > 0)
  # ink extent within a few pixels of the measured advance width
  expect_lt(abs(max(ink) - 20 - w), 6)
})

test_that("invalid UTF-8 becomes U+FFFD and latin1 text is converted", {
  skip_if_not_installed("xml2")
  bad <- "caf\xe9 ok"
  Encoding(bad) <- "bytes"
  bad <- rawToChar(charToRaw(bad))  # unmarked, invalid in UTF-8
  lat <- "caf\xe9"
  Encoding(lat) <- "latin1"
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  text(0.5, 0.6, bad)
  text(0.5, 0.3, lat)
  strs <- strsplit(ugd_render(as = "strings"), "\n", fixed = TRUE)[[1]]
  Encoding(strs) <- "UTF-8"
  expect_true("caf\uFFFD ok" %in% strs)
  expect_true("caf\u00E9" %in% strs)
  expect_s3_class(xml2::read_xml(ugd_render(as = "svg")), "xml_document")
  expect_type(jsonlite::fromJSON(ugd_render(as = "json")), "list")
  if ("png" %in% ugd_renderers()$id) {
    expect_gt(length(ugd_render(as = "png")), 0)
  }
})

test_that("unnamed font lists give a clear error", {
  expect_error(
    ugd(user_fonts = list(list(plain = "font.ttf"))),
    "named by font family"
  )
  expect_error(
    ugd(system_fonts = list("Arial")),
    "named by font family"
  )
})
