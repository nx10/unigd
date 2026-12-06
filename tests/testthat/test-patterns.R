# Gradient and pattern fills (R >= 4.1 graphics engine definitions).

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

lin <- function(...) grDevices:::.linearGradientPattern(c("red", "blue"), c(0, 1), 0, 0, 1, 1, ...)

gradient_page <- function() {
  grid::grid.newpage()
  grid::grid.rect(width = 0.5, height = 0.5, gp = grid::gpar(
    fill = grid::linearGradient(c("red", "#0000FF80"), x1 = 0, y1 = 0.5, x2 = 1, y2 = 0.5)))
}

test_that("the device reports gradients, patterns and the other features", {
  ugd()
  on.exit(dev.off())
  cap <- dev.capabilities()
  expect_equal(cap$patterns, c("LinearGradient", "RadialGradient", "TilingPattern"))
  expect_true(cap$clippingPaths)
  expect_equal(cap$masks, c("alpha", "luminance"))
  expect_equal(cap$compositing, grDevices:::compositingOperators)
  expect_true(cap$transformations)
  expect_true(cap$paths)
  expect_true(cap$glyphs)
})

test_that("setPattern returns the lowest free index and releasePattern frees it", {
  ugd()
  on.exit(dev.off())
  release <- function(ref) unigd:::unigd_test_release_pattern_(dev.cur(), ref)
  set <- function() grDevices:::.setPattern(lin())
  expect_equal(set(), 0L)
  expect_equal(set(), 1L)
  expect_equal(set(), 2L)
  release(1L)
  expect_equal(set(), 1L)
  release(0L)
  expect_warning(release(0L), "non-existent pattern")
  expect_warning(release(7L), "non-existent pattern")
  # NULL releases all
  release(NULL)
  expect_warning(release(2L), "non-existent pattern")
  expect_equal(set(), 0L)
})

test_that("gradients are written to JSON with their stops and extend", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient(
    c("red", "#0000FF80"), stops = c(0.2, 0.9), x1 = 0, y1 = 0, x2 = 1, y2 = 0,
    extend = "reflect")))
  grid::grid.circle(gp = grid::gpar(fill = grid::radialGradient(
    c("white", "black"), cx1 = 0.4, r1 = 0.1, r2 = 0.5, extend = "none")))
  doc <- json_doc()
  expect_length(doc$patterns, 2)
  p <- doc$patterns[[1]]
  expect_equal(p$type, "linear_gradient")
  expect_equal(p$extend, "reflect")
  expect_equal(c(p$x1, p$y1, p$x2, p$y2), c(0, 200, 300, 200))
  expect_equal(vapply(p$stops, function(s) s$offset, 0), c(0.2, 0.9))
  expect_equal(vapply(p$stops, function(s) s$col, ""), c("#FF0000", "#0000FF80"))
  p <- doc$patterns[[2]]
  expect_equal(p$type, "radial_gradient")
  expect_equal(p$extend, "none")
  expect_equal(c(p$cx1, p$cy1, p$r1, p$cx2, p$cy2, p$r2), c(130, 100, 20, 150, 100, 100))
  dc <- doc$draw_calls
  expect_equal(dc[[1]]$type, "rect")
  expect_equal(dc[[1]]$pattern, 0)
  expect_equal(dc[[2]]$type, "circle")
  expect_equal(dc[[2]]$pattern, 1)
})

test_that("a tiling pattern records what its function draws", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  inner <- grid::linearGradient(c("navy", "white"))
  tile <- grid::gTree(children = grid::gList(
    grid::circleGrob(r = 0.3, gp = grid::gpar(fill = inner)),
    grid::rectGrob(vp = grid::viewport(width = 0.3, height = 0.3, clip = "on"),
                   gp = grid::gpar(fill = "red"))))
  grid::grid.rect(gp = grid::gpar(fill = grid::pattern(
    tile, width = grid::unit(50, "bigpts"), height = grid::unit(40, "bigpts"),
    extend = "repeat")))
  grid::grid.polygon(c(0, 1, 1), c(0, 0, 1), gp = grid::gpar(fill = "gold"))
  doc <- json_doc()
  expect_length(doc$patterns, 1)
  p <- doc$patterns[[1]]
  expect_equal(p$type, "tiling")
  expect_equal(p$extend, "repeat")
  expect_equal(c(p$x, p$y, p$w, p$h), c(125, 80, 50, 40))
  types <- vapply(p$draw_calls, function(d) d$type, "")
  expect_equal(types, c("circle", "rect"))
  # the gradient of the circle belongs to the tile
  expect_length(p$patterns, 1)
  expect_equal(p$draw_calls[[1]]$pattern, 0)
  # the clipped viewport is a clip of the tile, not of the page
  clip <- Filter(function(c) c$id == p$draw_calls[[2]]$clip_id, p$clips)[[1]]
  expect_equal(c(clip$x, clip$y, clip$w, clip$h), c(105, 70, 90, 60))
  expect_length(doc$clips, 1)
  # drawing on the page continues where it was
  dc <- doc$draw_calls
  expect_equal(vapply(dc, function(d) d$type, ""), c("rect", "polygon"))
  expect_equal(dc[[1]]$pattern, 0)
  expect_null(dc[[2]]$pattern)
  expect_equal(dc[[2]]$fill, "#FFD700")
  expect_equal(dc[[1]]$clip_id, dc[[2]]$clip_id)
})

test_that("an error in a tiling pattern keeps the page drawing", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  bad <- grid::gTree(children = grid::gList(grid::circleGrob()), cl = "badgrob")
  makeContent.badgrob <- function(x) stop("tile failed")
  registerS3method("makeContent", "badgrob", makeContent.badgrob,
                   envir = asNamespace("grid"))
  expect_error(grid::grid.rect(gp = grid::gpar(fill = grid::pattern(bad))), "tile failed")
  grid::grid.circle(gp = grid::gpar(fill = "blue"))
  doc <- json_doc()
  expect_equal(vapply(doc$draw_calls, function(d) d$type, ""), c("rect", "circle"))
  expect_null(doc$patterns)
})

test_that("a tiling pattern error at top level drops the failed drawing", {
  skip_on_wasm("starts R subprocesses")
  # R cleans up (GEonExit) before the C++ frames of the tile unwind; run in a
  # script so the error reaches top level.
  skip_on_cran()
  skip_if_not_installed("jsonlite")
  skip_if(getRversion() < "4.4.0", "needs options(catch.script.errors)")
  script <- tempfile(fileext = ".R")
  on.exit(unlink(script))
  writeLines(c(
    "options(catch.script.errors = TRUE)",
    sprintf(".libPaths(%s)", paste(deparse(.libPaths()), collapse = "")),
    "library(unigd)",
    "ugd(width = 300, height = 200)",
    "d <- dev.cur()",
    "grid::grid.newpage()",
    "n <- 0",
    "registerS3method('drawDetails', 'unigd_tile_fail', function(x, recording) {",
    "  n <<- n + 1",
    "  grid::grid.circle(r = 0.1)",
    "  if (n >= 2) stop('tile failed')",
    "}, envir = asNamespace('grid'))",
    "# the first rect is drawn before the second one's pattern fails",
    "grid::grid.rect(x = c(0.25, 0.75), width = 0.4, gp = grid::gpar(",
    "  fill = grid::pattern(grid::grob(cl = 'unigd_tile_fail'), group = FALSE)))",
    "{",
    "  unigd:::unigd_test_call_start_(d, 'render', 333, 222)",
    "  unigd:::unigd_test_call_poll_(3000)",
    "  r <- unigd:::unigd_test_call_finish_()",
    "}",
    "cat('served', grepl('width=\"333.00\"', r$output, fixed = TRUE), '\\n')",
    "grid::grid.circle(r = 0.05)",
    "types <- function(...) vapply(jsonlite::fromJSON(ugd_render(as = 'json', ...),",
    "  simplifyVector = FALSE)$draw_calls, function(d) d$type, '')",
    "cat('page', types(), '\\n')",
    "cat('replay', types(width = 333, height = 222), '\\n')"
  ), script)
  out <- suppressWarnings(system2(file.path(R.home("bin"), "Rscript"), shQuote(script),
                                  stdout = TRUE, stderr = TRUE))
  line <- function(key) {
    l <- grep(paste0("^", key, " "), out, value = TRUE)
    if (length(l) == 0) return(NA_character_)
    trimws(sub(paste0("^", key, " "), "", l[1]))
  }
  expect_match(paste(out, collapse = "\n"), "tile failed", fixed = TRUE)
  # not busy: a client render right after the error replays at its size
  expect_equal(line("served"), "TRUE")
  # the page matches its replay
  expect_equal(line("page"), "circle")
  expect_equal(line("replay"), "circle")
})

test_that("Cairo vector tiles repeat at the tile size on fractional pages", {
  skip_if_not("pdf" %in% ugd_renderers()$id)
  ugd(width = 300.3, height = 225.3)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = grid::pattern(
    grid::circleGrob(r = 0.3), width = grid::unit(20, "bigpts"),
    height = grid::unit(15, "bigpts"), extend = "repeat")))
  raw <- ugd_render(as = "pdf")
  pdf <- rawToChar(raw[raw != as.raw(0)])
  Encoding(pdf) <- "bytes"
  num <- function(re) {
    as.numeric(regmatches(pdf, regexec(re, pdf, useBytes = TRUE))[[1]][-1])
  }
  xstep <- num("/XStep ([0-9.]+)")
  ystep <- num("/YStep ([0-9.]+)")
  m <- num("/Matrix \\[ ([-0-9.]+) [-0-9.]+ [-0-9.]+ ([-0-9.]+)")
  expect_equal(xstep * abs(m[1]), 20, tolerance = 1e-6)
  expect_equal(ystep * abs(m[2]), 15, tolerance = 1e-6)
})

test_that("plots without patterns have no pattern output", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  expect_false(grepl("pattern", ugd_render(as = "json"), fixed = TRUE))
  for (as in c("svg", "svgp")) {
    expect_false(grepl("Gradient|<pattern", ugd_render(as = as)), info = as)
  }
})

test_that("patterns survive release, replay at a new size and page removal", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  gradient_page()
  # the next page releases all patterns (grid.newpage()), the first page keeps
  # its own
  grid::grid.newpage()
  grid::grid.circle(gp = grid::gpar(fill = grid::radialGradient()))
  p1 <- json_doc(page = 1)$patterns
  expect_length(p1, 1)
  expect_equal(p1[[1]]$type, "linear_gradient")
  expect_equal(json_doc(page = 2)$patterns[[1]]$type, "radial_gradient")

  # replays at a new size draw the patterns again
  big <- json_doc(page = 1, width = 600, height = 400)
  expect_equal(c(big$patterns[[1]]$x1, big$patterns[[1]]$x2), c(150, 450))
  expect_equal(big$draw_calls[[1]]$pattern, 0)
  big2 <- json_doc(page = 2, width = 600, height = 400)
  expect_equal(big2$patterns[[1]]$r2, 200)

  # removing the newest page replays the one before it
  ugd_remove(page = 2)
  doc <- json_doc(width = 300, height = 200)
  expect_equal(doc$patterns[[1]]$type, "linear_gradient")
  expect_equal(c(doc$patterns[[1]]$x1, doc$patterns[[1]]$x2), c(75, 225))

  # an older page keeps its patterns when a later one is removed
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = grid::pattern(grid::circleGrob(r = 0.2))))
  ugd_remove(page = 2)
  expect_equal(json_doc(page = 1)$patterns[[1]]$type, "linear_gradient")
  for (as in intersect(c("png", "svg", "svgp", "pdf"), ugd_renderers()$id)) {
    expect_gt(length(ugd_render(page = 1, as = as)), 0)
  }
})

test_that("a render keeps its patterns while drawing goes on", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  gradient_page()
  before <- ugd_render(as = "json")
  grid::grid.circle(r = 0.1, gp = grid::gpar(fill = grid::radialGradient()))
  doc <- json_doc()
  expect_length(doc$patterns, 2)
  expect_equal(doc$draw_calls[[2]]$pattern, 1)
  expect_length(jsonlite::fromJSON(before, simplifyVector = FALSE)$patterns, 1)
})

test_that("SVG defines each pattern once and refers to it", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  g <- grid::linearGradient(c("red", "blue"), extend = "none")
  grid::grid.rect(x = 0.25, width = 0.3, gp = grid::gpar(fill = g))
  grid::grid.rect(x = 0.75, width = 0.3, gp = grid::gpar(fill = g))
  grid::grid.circle(r = 0.1, gp = grid::gpar(fill = grid::pattern(
    grid::circleGrob(r = 0.3, gp = grid::gpar(fill = grid::radialGradient())),
    width = 0.1, height = 0.1, extend = "reflect")))
  s <- ugd_render(as = "svg")
  x <- xml2::read_xml(s)
  ns <- c(d1 = "http://www.w3.org/2000/svg")
  # the gradient is resolved per rect (group = TRUE): two gradients, a tile and
  # the gradient inside the tile
  expect_length(xml2::xml_find_all(x, "//d1:defs/d1:linearGradient", ns), 2)
  expect_length(xml2::xml_find_all(x, "//d1:defs/d1:radialGradient", ns), 1)
  expect_length(xml2::xml_find_all(x, "//d1:defs/d1:pattern", ns), 1)
  # extend none: transparent outside the stops
  stops <- xml2::xml_find_all(x, "//d1:linearGradient[1]/d1:stop", ns)
  expect_equal(xml2::xml_attr(stops, "stop-opacity"), c("0.00", NA, NA, "0.00"))
  ids <- xml2::xml_attr(xml2::xml_find_all(x, "//d1:defs/*[@id]", ns), "id")
  refs <- regmatches(s, gregexpr("url\\(#([^)]+)\\)", s))[[1]]
  refs <- unique(sub("url\\(#([^)]+)\\)", "\\1", refs))
  expect_true(all(refs %in% c(ids, xml2::xml_attr(xml2::xml_find_all(x, "//*[@id]"), "id"))))
  expect_true(all(c("p0", "p1", "p2", "p3") %in% ids))

  # portable SVG: IDs carry a per-render suffix
  a <- ugd_render(as = "svgp")
  b <- ugd_render(as = "svgp")
  xa <- xml2::read_xml(a)
  pid <- xml2::xml_attr(xml2::xml_find_all(xa, "//d1:defs/d1:pattern", ns), "id")
  expect_match(pid, "^p[0-9]+-.+")
  expect_false(identical(pid, xml2::xml_attr(xml2::xml_find_all(
    xml2::read_xml(b), "//d1:defs/d1:pattern", ns), "id")))
  expect_match(a, sprintf("fill=\"url(#%s)\"", pid), fixed = TRUE)
})

test_that("Cairo renderers fill with gradients", {
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 200, height = 100, bg = "white")
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(col = NA, fill = grid::linearGradient(
    c("red", "blue"), x1 = 0, y1 = 0.5, x2 = 1, y2 = 0.5)))
  img <- png::readPNG(ugd_render(as = "png"))
  left <- img[50, 5, 1:3]
  right <- img[50, 195, 1:3]
  expect_gt(left[1], 0.9)
  expect_lt(left[3], 0.1)
  expect_lt(right[1], 0.1)
  expect_gt(right[3], 0.9)
})

test_that("TikZ fills gradients with the mean stop colour", {
  ugd(width = 200, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient(c("#FF0000", "#0000FF"))))
  expect_match(ugd_render(as = "tikz"), "fill={rgb,255:red,128; green,0; blue,128}",
               fixed = TRUE)
})
