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

svg_style <- function(svg) {
  xml2::xml_text(xml2::xml_find_first(xml2::read_xml(svg), "//d1:style"))
}

test_that("web_fonts are imported first in the svg and svgz style block", {
  url <- "https://fonts.example.com/css2?family=Roboto&display=swap"
  for (fmt in c("svg", "svgz")) {
    out <- ugd_render_inline(plot.new(), as = fmt, web_fonts = url)
    if (fmt == "svgz") out <- rawToChar(memDecompress(out, type = "gzip"))
    lines <- trimws(strsplit(svg_style(out), "\n")[[1]])
    lines <- lines[nzchar(lines)]
    expect_equal(lines[1], paste0("@import url(\"", url, "\");"))
    expect_match(lines[2], "^[.]httpgd line,")
  }
})

test_that("web_fonts accept font faces, rules and family names", {
  face <- structure(
    paste0(
      "    @font-face {\n      font-family: \"A\";\n",
      "      src: url(a.woff2);\n    }"
    ),
    class = c("font_face", "character")
  )
  # at-rules in any case, surrounding whitespace is trimmed
  rule <- "  @FONT-FACE { font-family: B; src: url(b.woff2); }\n"
  local_mocked_bindings(fonts_as_import = function(family, type) {
    expect_equal(type, "url")
    paste0("https://fonts.example.com/", family, ".css")
  })
  style <- svg_style(ugd_render_inline(plot.new(),
    web_fonts = list(
      face, rule, " DATA:text/css,x", "C", "@Import url(d.css);"
    )
  ))
  # @import rules must precede all other rules
  expect_match(style, paste0(
    "^\n    @import url[(]\"DATA:text/css,x\"[)];\n",
    "    @import url[(]\"https://fonts.example.com/C.css\"[)];\n",
    "    @Import url[(]d.css[)];\n",
    "    @font-face [{]\n      font-family: \"A\";.*[}]\n",
    "    @FONT-FACE [{] font-family: B; src: url[(]b.woff2[)]; [}]\n",
    "[.]httpgd line,"
  ))

  expect_warning(
    style <- svg_style(ugd_render_inline(plot.new(),
      web_fonts = "<link href=\"https://fonts.example.com/a.css\">"
    )),
    "link tags"
  )
  expect_no_match(style, "fonts.example.com", fixed = TRUE)
  expect_error(ugd(web_fonts = list(1)), "web_fonts")
  expect_error(ugd(web_fonts = list(c("a", "b"))), "web_fonts")
  expect_error(ugd(web_fonts = NA_character_), "web_fonts")
})

test_that("web font families that can not be looked up are left out", {
  default <- ugd_render_inline(plot.new())
  # not found: no import, also no empty one
  local_mocked_bindings(fonts_as_import = function(family, type) character())
  expect_identical(ugd_render_inline(plot.new(), web_fonts = "X"), default)
  local_mocked_bindings(fonts_as_import = function(family, type) "")
  expect_identical(ugd_render_inline(plot.new(), web_fonts = "X"), default)

  # lookup fails (e.g. offline): a warning, and the device still opens
  local_mocked_bindings(fonts_as_import = function(family, type) {
    stop("cannot open the connection")
  })
  expect_warning(
    svg <- ugd_render_inline(plot.new(),
      web_fonts = c("Missing Family", "https://a.example/f.css")
    ),
    "`Missing Family`.*cannot open the connection"
  )
  lines <- trimws(strsplit(svg_style(svg), "\n")[[1]])
  lines <- lines[nzchar(lines)]
  expect_equal(lines[1], "@import url(\"https://a.example/f.css\");")
  expect_match(lines[2], "^[.]httpgd line,")
})

test_that("web_fonts can not break out of the URL or the CDATA section", {
  url <- paste0(
    "https://a.example/\"); } .httpgd text { display: none; } ",
    "]]></style>\\\nx"
  )
  x <- xml2::read_xml(ugd_render_inline({
    plot.new()
    text(0.5, 0.5, "a")
  }, web_fonts = url))
  # one style element, its text is the CSS as written
  expect_length(xml2::xml_find_all(x, "//d1:style"), 1)
  expect_length(xml2::xml_find_all(x, ".//d1:text"), 1)
  style <- xml2::xml_text(xml2::xml_find_first(x, "//d1:style"))
  escaped <- paste0(
    "https://a.example/\\\"); } .httpgd text { display: none; } ",
    "]]>\\3C /style>\\\\\\a x"
  )
  import <- paste0("@import url(\"", escaped, "\");\n")
  expect_true(grepl(import, style, fixed = TRUE))
  # nothing outside the CSS string: the line ends after the url()
  imports <- grep("@import", strsplit(style, "\n")[[1]], value = TRUE)
  expect_length(imports, 1)
  expect_match(imports, "\");$")
  # no "<", which could end an HTML <style> element
  expect_no_match(ugd_web_fonts_css(url), "<", fixed = TRUE)
})

test_that("default SVG output has no web fonts", {
  default <- ugd_render_inline(plot.new())
  for (none in list(list(), character(), NULL)) {
    expect_identical(ugd_render_inline(plot.new(), web_fonts = none), default)
  }
  expect_match(svg_style(default), "^\\s*[.]httpgd line,", perl = TRUE)
})

test_that("ugd_web_fonts_css() is the CSS of the SVG, and can be passed back", {
  local_mocked_bindings(fonts_as_import = function(family, type) {
    paste0("https://fonts.example.com/", family, ".css")
  })
  fonts <- list("@font-face { font-family: A; src: url(a.woff2); }", "B")
  css <- ugd_web_fonts_css(fonts)
  expect_equal(
    trimws(strsplit(css, "\n")[[1]]),
    c(
      "@import url(\"https://fonts.example.com/B.css\");",
      "@font-face { font-family: A; src: url(a.woff2); }"
    )
  )
  svg <- ugd_render_inline(plot.new(), web_fonts = fonts)
  expect_true(grepl(css, svg_style(svg), fixed = TRUE))
  # passed back, it gives the same SVG and is not looked up again
  local_mocked_bindings(fonts_as_import = function(family, type) stop("lookup"))
  expect_no_warning(again <- ugd_render_inline(plot.new(), web_fonts = css))
  expect_identical(again, svg)
  # none: an empty string, which is no web fonts
  expect_identical(ugd_web_fonts_css(list()), "")
  expect_identical(
    ugd_render_inline(plot.new(), web_fonts = ""),
    ugd_render_inline(plot.new())
  )
})

test_that("portable SVGs have no web fonts", {
  for (fmt in c("svgp", "svgzp")) {
    out <- ugd_render_inline(plot.new(),
      as = fmt, web_fonts = "https://a.example/f.css"
    )
    if (fmt == "svgzp") out <- rawToChar(memDecompress(out, type = "gzip"))
    expect_no_match(out, "a.example", fixed = TRUE)
  }
})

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
  expect_match(style, "[.]httpgd text[{]white-space:pre[}]")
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
  expect_match(style_attr(lines, "stroke-dasharray"), "^3, 3$")
  # text keeps its own style
  expect_false(anyNA(xml2::xml_attr(xml2::xml_find_all(x, ".//d1:text"), "style")))
  # shapes inherit exactly the properties their group sets
  expect_equal(xml2::xml_attr(group, "class"), "iw is")
  expect_equal(xml2::xml_attr(xml2::xml_parent(lines[[1]]), "class"), "iw id")
  style <- xml2::xml_text(xml2::xml_find_first(x, "//d1:style"))
  expect_match(style, "[.]httpgd [.]is>[*][{]stroke:inherit[}]")
  expect_match(style, "[.]httpgd circle[{]")

  x <- xml2::read_xml(ugd_render_inline(draw(), as = "svgp"))
  circles <- xml2::xml_find_all(x, ".//d1:circle")
  expect_equal(xml2::xml_attr(circles, "stroke"), c(rep(NA, 3), "#0000FF"))
  group <- xml2::xml_parent(circles[[1]])
  expect_equal(xml2::xml_attr(group, "stroke"), "#FF0000")
  expect_equal(xml2::xml_attr(group, "fill"), "none")
  expect_length(xml2::xml_children(group), 3)
})

test_that("SVG numbers have no trailing zeros, leading zero or sign of zero", {
  for (as in c("svg", "svgp")) {
    s <- ugd_render_inline({
      plot.new()
      rect(0, 0.25, 0.5, 0.75, col = rgb(1, 0, 0, 0.5), lwd = 2)
    }, as = as, width = 400, height = 300)
    expect_match(s, 'width="400" height="300"', fixed = TRUE)
    expect_match(s, "[\" ]1[.]5[;\"]")
    expect_match(s, "[\" ][.]5[;\"]")
    s <- sub(".*class=\"httpgd\"", "", s)
    # the random ID suffixes are no numbers
    s <- gsub("([a-z][0-9]*-)[0-9a-f]{12}", "\\1", s)
    nums <- unlist(regmatches(s, gregexpr("-?([0-9]+[.]?[0-9]*|[.][0-9]+)", s)))
    expect_false(any(grepl("[.][0-9]*0$|[.]$|^-?0[.]|^-0$", nums)))
  }
})

test_that("SVG lines with a transparent stroke are left out", {
  for (as in c("svg", "svgp")) {
    x <- xml2::read_xml(ugd_render_inline({
      plot.new()
      abline(h = 1:3 / 4, col = "transparent")
      segments(0, 0, 1, 1)
    }, as = as))
    lines <- xml2::xml_find_all(x, ".//d1:line")
    expect_length(lines, 1)
    expect_length(xml2::xml_find_all(x, ".//d1:g[not(@*)]"), 0)
  }
})

test_that("SVG shapes without a stroke have no line properties", {
  draw <- function() {
    plot.new()
    rect(0.1, 0.1, 0.2, 0.2, col = "red", border = NA, lwd = 3, lty = 2, ljoin = "mitre")
    rect(0.3, 0.1, 0.4, 0.2, col = "red", border = NA, lwd = 1)
  }
  x <- xml2::read_xml(ugd_render_inline(draw(), as = "svg"))
  drawn <- ".//d1:rect[@x and not(ancestor::d1:clipPath)]"
  rects <- xml2::xml_find_all(x, drawn)
  expect_length(rects, 2)
  # one style group, as the line properties of no stroke do not count
  group <- xml2::xml_parent(rects[[1]])
  expect_length(xml2::xml_children(group), 2)
  expect_equal(xml2::xml_attr(group, "style"), "stroke: none;fill: #FF0000;")
  expect_equal(xml2::xml_attr(rects, "style"), rep(NA_character_, 2))
  x <- xml2::read_xml(ugd_render_inline(draw(), as = "svgp"))
  group <- xml2::xml_parent(xml2::xml_find_first(x, drawn))
  expect_length(xml2::xml_children(group), 2)
  expect_false(any(grepl("^stroke", names(xml2::xml_attrs(group)))))
})

test_that("SVG leaves out unstroked polygons that are one point", {
  draw <- function(border) {
    plot.new()
    polygon(c(0.5, 0.5000001, 0.5), c(0.5, 0.5, 0.5000001), col = "red", border = border)
  }
  for (as in c("svg", "svgp")) {
    x <- xml2::read_xml(ugd_render_inline(draw(NA), as = as))
    expect_length(xml2::xml_find_all(x, ".//d1:polygon"), 0)
    x <- xml2::read_xml(ugd_render_inline(draw("black"), as = as))
    expect_length(xml2::xml_find_all(x, ".//d1:polygon"), 1)
  }
})

test_that("SVG writes each clip once, and no empty or bare groups", {
  draw <- function() {
    plot.new()
    for (i in 1:3) {
      grid::pushViewport(grid::viewport(0.5, 0.5, 0.5, 0.5, clip = "on"))
      grid::grid.rect()
      grid::grid.text("a")
      grid::popViewport()
    }
    rasterImage(as.raster(matrix("red")), 0, 0, 0.1, 0.1)
  }
  for (as in c("svg", "svgp")) {
    s <- ugd_render_inline(draw(), as = as)
    x <- xml2::read_xml(s)
    clips <- xml2::xml_find_all(x, ".//d1:clipPath")
    shapes <- vapply(clips, function(c) as.character(xml2::xml_child(c)), "")
    expect_false(anyDuplicated(shapes) > 0)
    groups <- xml2::xml_find_all(x, ".//d1:g[@clip-path]")
    refs <- sub("^url[(]#(.*)[)]$", "\\1", xml2::xml_attr(groups, "clip-path"))
    expect_true(all(refs %in% xml2::xml_attr(clips, "id")))
    # adjacent groups with the same clip are merged
    expect_false(any(refs[-1] == refs[-length(refs)]))
    expect_true(all(xml2::xml_length(groups) > 0))
    expect_length(xml2::xml_find_all(x, ".//d1:g[not(@*)]"), 0)
    expect_equal(xml2::xml_attr(xml2::xml_find_all(x, ".//d1:text"), "space"), rep("preserve", 3))
  }
})

test_that("portable SVG IDs end in 12 random hex digits", {
  ids <- replicate(2, {
    x <- xml2::read_xml(ugd_render_inline(plot.new(), as = "svgp"))
    xml2::xml_attr(xml2::xml_find_first(x, ".//d1:clipPath"), "id")
  })
  expect_match(ids, "^c[0-9]+-[0-9a-f]{12}$")
  expect_false(ids[1] == ids[2])
})
