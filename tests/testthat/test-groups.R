# Groups, compositing operators and transformations (R >= 4.2).

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

types <- function(dcs) vapply(dcs, function(d) d$type, "")

define_group <- function(src, op = "over", dst = NULL) {
  grDevices:::.defineGroup(src, op, dst)
}

use_group <- function(ref, trans = NULL) grDevices:::.useGroup(ref, trans)

rect_fun <- function(...) function() grid::grid.rect(gp = grid::gpar(...))

test_that("the device reports all compositing operators, transformations and paths", {
  ugd()
  on.exit(dev.off())
  cap <- dev.capabilities()
  expect_equal(cap$compositing, grDevices:::compositingOperators)
  expect_true(cap$transformations)
  expect_true(cap$paths)
})

test_that("defineGroup, useGroup and releaseGroup follow R's Cairo device", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  d <- dev.cur()
  on.exit(dev.off())
  release <- function(ref) unigd:::unigd_test_release_group_(d, ref)
  grid::grid.newpage()
  f <- rect_fun(fill = "red")
  # the lowest free index
  expect_equal(define_group(f), 0L)
  expect_equal(define_group(f), 1L)
  expect_equal(define_group(f), 2L)
  release(1L)
  expect_equal(define_group(f), 1L)
  # a group defined while one is recorded gets another index
  st <- new.env()
  expect_equal(define_group(function() st$inner <- define_group(f)), 3L)
  expect_equal(st$inner, 4L)
  # defining draws nothing; using does
  expect_length(json_doc()$draw_calls, 0)
  use_group(0L)
  use_group(2L, diag(3))
  expect_equal(types(json_doc()$draw_calls), c("group", "group"))
  # releasing: one, unknown ones (warning), all with NULL
  release(c(0L, 2L))
  expect_warning(release(2L), "non-existent group")
  expect_warning(use_group(2L), "Unknown group")
  expect_warning(use_group(-1L), "Groups exhausted")
  release(NULL)
  expect_warning(use_group(1L), "Unknown group")
  expect_equal(define_group(f), 0L)
  # the page keeps the groups it uses
  expect_length(json_doc()$groups, 2)
})

test_that("groups are written to JSON with their operator, destination and source", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "gold"))
  grid::grid.group(grid::circleGrob(r = 0.2, gp = grid::gpar(fill = "red")), "xor",
                   grid::rectGrob(width = 0.5, gp = grid::gpar(fill = "blue")))
  grid::grid.group(grid::circleGrob(gp = grid::gpar(fill = grid::linearGradient())),
                   "multiply")
  grid::grid.circle()
  doc <- json_doc()
  dc <- doc$draw_calls
  expect_equal(types(dc), c("rect", "group", "group", "circle"))
  expect_equal(vapply(dc[2:3], function(d) d$group, 0L), 0:1)
  expect_equal(unlist(dc[[2]]$transform), c(1, 0, 0, 1, 0, 0))
  g <- doc$groups
  expect_equal(vapply(g, function(x) x$op, ""), c("xor", "multiply"))
  expect_equal(vapply(g, function(x) x$id, 0L), 0:1)
  # the destination and source are pages of the device's size
  expect_equal(types(g[[1]]$destination$draw_calls), "rect")
  expect_equal(types(g[[1]]$source$draw_calls), "circle")
  expect_equal(g[[1]]$source$draw_calls[[1]]$r, 40)
  expect_equal(c(g[[1]]$source$clips[[1]]$w, g[[1]]$source$clips[[1]]$h), c(300, 200))
  # no destination, and patterns of their own
  expect_null(g[[2]]$destination)
  expect_equal(g[[2]]$source$patterns[[1]]$type, "linear_gradient")
  expect_null(doc$patterns)
})

test_that("every operator is recorded", {
  skip_if_not_installed("jsonlite")
  ugd(width = 100, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  ops <- grDevices:::compositingOperators
  for (op in ops) grid::grid.group(grid::rectGrob(), op)
  expect_equal(vapply(json_doc()$groups, function(x) x$op, ""), ops)
})

test_that("plots without groups or paths have no group output", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(),
                                    clip = grid::rectGrob(width = 0.5)))
  grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient()))
  grid::grid.circle(gp = grid::gpar(fill = "red"))
  doc <- ugd_render(as = "json")
  expect_false(grepl("group|stroke_fill", doc))
  for (as in c("svg", "svgp")) {
    s <- ugd_render(as = as)
    expect_false(grepl("<use|\\.ug|mix-blend", s), info = as)
  }
})

test_that("useGroup transforms with R's 3x3 matrix", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  ref <- define_group(rect_fun(fill = "red"))
  # (x, y, 1) %*% m: a scale, a shear and a translation
  m <- matrix(c(2, 0.5, 10, 0, 3, 20, 0, 0, 1), 3)
  use_group(ref, m)
  expect_equal(unlist(json_doc()$draw_calls[[1]]$transform), c(2, 0, 0.5, 3, 10, 20))
  # grid.use() in a viewport of another place and size
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(0.25, 0.5, 0.5, 1))
  grid::grid.define(grid::rectGrob(), name = "r")
  grid::popViewport()
  grid::pushViewport(grid::viewport(0.75, 0.25, 0.5, 0.5))
  grid::grid.use("r")
  t <- unlist(json_doc()$draw_calls[[1]]$transform)
  # the group's centre (75, 100) goes to the viewport's (225, 150), halved in y
  expect_equal(t[1:4], c(1, 0, 0, 0.5))
  expect_equal(c(t[1] * 75 + t[3] * 100 + t[5], t[2] * 75 + t[4] * 100 + t[6]), c(225, 150))
})

test_that("a source made a group and a group in a source nest", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  inner <- grid::groupGrob(grid::circleGrob(), "multiply", grid::rectGrob())
  grid::grid.group(grid::gTree(children = grid::gList(grid::rectGrob(), inner)), "xor")
  doc <- json_doc()
  expect_length(doc$groups, 1)
  src <- doc$groups[[1]]$source
  expect_equal(types(src$draw_calls), c("rect", "group"))
  expect_equal(src$groups[[1]]$op, "multiply")
  expect_equal(types(src$groups[[1]]$source$draw_calls), "circle")
})

test_that("groups are masked and clipped where they are used, not inside", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(r = 0.3),
                                    clip = grid::rectGrob(width = 0.5)))
  grid::grid.group(grid::gTree(children = grid::gList(grid::rectGrob(), grid::circleGrob())))
  doc <- json_doc()
  dc <- doc$draw_calls[[1]]
  expect_equal(dc$type, "group")
  expect_equal(dc$mask, 0L)
  expect_false(is.null(doc$clips[[dc$clip_id + 1]]$path))
  # grid draws the content of a group without a mask
  src <- doc$groups[[1]]$source
  expect_null(src$masks)
  expect_true(all(vapply(src$draw_calls, function(d) is.null(d$mask), TRUE)))
})

test_that("a group in a tiling pattern and a pattern in a group are kept", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  hole <- grid::groupGrob(grid::rectGrob(width = 0.4), "dest.out", grid::circleGrob())
  grid::grid.rect(gp = grid::gpar(fill = grid::pattern(
    hole, width = grid::unit(40, "bigpts"), height = grid::unit(40, "bigpts"))))
  doc <- json_doc()
  tile <- doc$patterns[[1]]
  expect_equal(types(tile$draw_calls), "group")
  expect_equal(tile$groups[[1]]$op, "dest.out")
  expect_null(doc$groups)
})

test_that("a group defined while a path is recorded is ignored", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  d <- dev.cur()
  on.exit(dev.off())
  grid::grid.newpage()
  st <- new.env()
  path <- function() {
    # R's graphics engine ignores it ...
    st$engine <- define_group(rect_fun())
    # ... and so does the device, called directly
    st$device <- unigd:::unigd_test_define_group_(d, rect_fun(), 3L, NULL)
    grid::grid.circle(r = 0.2)
  }
  expect_warning(grDevices:::.setClipPath(grDevices:::.clipPath(path, "winding"), NULL),
                 "Group definition ignored")
  expect_null(st$engine)
  expect_null(st$device)
  grid::grid.stroke(grid::circleGrob(), gp = grid::gpar(col = "red"))
  suppressWarnings(grid::grid.fill(grid::gTree(children = grid::gList(grid::rectGrob(),
    grid::groupGrob(grid::circleGrob())))))
  doc <- json_doc()
  expect_null(doc$groups)
  expect_equal(types(doc$draw_calls), c("stroke_fill", "stroke_fill"))
})

test_that("an error in a group keeps the page drawing and frees the index", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  expect_error(define_group(function() {
    grid::grid.circle()
    stop("group failed")
  }, "xor", rect_fun()), "group failed")
  expect_equal(define_group(rect_fun()), 0L)
  grid::grid.circle(gp = grid::gpar(fill = "blue"))
  doc <- json_doc()
  expect_equal(types(doc$draw_calls), c("rect", "circle"))
  expect_null(doc$groups)
})

test_that("a group error at top level drops the failed drawing", {
  skip_on_wasm("starts R subprocesses")
  # R cleans up (GEonExit) before the C++ frames of the group unwind; run in a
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
    "registerS3method('drawDetails', 'unigd_group_fail', function(x, recording) {",
    "  grid::grid.circle(r = 0.1)",
    "  stop('group failed')",
    "}, envir = asNamespace('grid'))",
    "# the rect is drawn before the group fails",
    "grid::grid.draw(grid::gTree(children = grid::gList(grid::rectGrob(),",
    "  grid::groupGrob(grid::grob(cl = 'unigd_group_fail')))))",
    "{",
    "  unigd:::unigd_test_call_start_(d, 'render', 333, 222)",
    "  unigd:::unigd_test_call_poll_(3000)",
    "  r <- unigd:::unigd_test_call_finish_()",
    "}",
    "cat('served', grepl('width=\"333.00\"', r$output, fixed = TRUE), '\\n')",
    "grid::grid.circle(r = 0.05)",
    "doc <- function(...) jsonlite::fromJSON(ugd_render(as = 'json', ...),",
    "  simplifyVector = FALSE)",
    "types <- function(...) vapply(doc(...)$draw_calls, function(d) d$type, '')",
    "cat('page', types(), '\\n')",
    "cat('replay', types(width = 333, height = 222), '\\n')",
    "cat('groups', length(doc()$groups), '\\n')",
    "cat('index', grDevices:::.defineGroup(function() NULL, 'over', NULL), '\\n')"
  ), script)
  out <- suppressWarnings(system2(file.path(R.home("bin"), "Rscript"), shQuote(script),
                                  stdout = TRUE, stderr = TRUE))
  line <- function(key) {
    l <- grep(paste0("^", key, " "), out, value = TRUE)
    if (length(l) == 0) return(NA_character_)
    trimws(sub(paste0("^", key, " "), "", l[1]))
  }
  expect_match(paste(out, collapse = "\n"), "group failed", fixed = TRUE)
  # not busy: a client render right after the error replays at its size
  expect_equal(line("served"), "TRUE")
  # the page matches its replay
  expect_equal(line("page"), "circle")
  expect_equal(line("replay"), "circle")
  expect_equal(line("groups"), "0")
  # the failed group's index is free again
  expect_equal(line("index"), "0")
})

test_that("the device counts as drawing while a group is recorded", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  grid::grid.rect()
  st <- new.env()
  define_group(function() {
    unigd_test_call_start_(d, "render", 333, 222)
    st$served <- unigd_test_call_poll_(2000)
    grid::grid.rect()
  })
  res <- unigd_test_call_finish_()
  expect_true(st$served)
  expect_true(res$ok)
  # served without a replay, at the stored size
  expect_match(res$output, 'width="400.00"', fixed = TRUE)
})

test_that("groups survive release, replay at a new size and page removal", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  group_r <- function(doc) doc$groups[[1]]$source$draw_calls[[1]]$r
  circle_group_page <- function(r) {
    grid::grid.newpage()
    grid::grid.define(grid::circleGrob(r = r), name = "c")
    grid::grid.use("c")
  }
  circle_group_page(0.25)
  # the next page releases all groups (grid.newpage()), the first page keeps
  # its own
  grid::grid.newpage()
  grid::grid.group(grid::rectGrob(width = 0.5))
  expect_equal(group_r(json_doc(page = 1)), 50)
  expect_equal(json_doc(page = 2)$groups[[1]]$source$draw_calls[[1]]$type, "rect")

  # replays at a new size record the groups again
  big <- json_doc(page = 1, width = 600, height = 400)
  expect_equal(group_r(big), 100)
  expect_equal(big$draw_calls[[1]]$group, 0L)

  # removing the newest page replays the one before it
  ugd_remove(page = 2)
  expect_equal(group_r(json_doc(width = 300, height = 200)), 50)
  # its group can be used again after the replay
  grid::grid.use("c")
  doc <- json_doc()
  expect_equal(types(doc$draw_calls), c("group", "group"))
  expect_length(doc$groups, 1)

  # an older page keeps its groups when a later one is removed
  circle_group_page(0.1)
  grid::grid.newpage()
  grid::grid.rect()
  ugd_remove(page = 2)
  expect_equal(group_r(json_doc(page = 1)), 50)
  for (as in intersect(c("png", "svg", "svgp", "pdf", "tikz"), ugd_renderers()$id)) {
    expect_gt(length(ugd_render(page = 1, as = as)), 0)
  }
})

test_that("a render keeps its groups while drawing goes on", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.group(grid::circleGrob())
  before <- ugd_render(as = "json")
  grid::grid.group(grid::rectGrob(), "xor")
  expect_length(json_doc()$groups, 2)
  expect_length(jsonlite::fromJSON(before, simplifyVector = FALSE)$groups, 1)
})

test_that("SVG defines groups and uses them with their transformation", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.define(grid::gTree(children = grid::gList(
    grid::rectGrob(gp = grid::gpar(fill = "blue")),
    grid::rectGrob(width = 0.5, gp = grid::gpar(fill = "blue")))), name = "g")
  grid::grid.use("g")
  grid::pushViewport(grid::viewport(width = 0.5, angle = 30))
  grid::grid.use("g")
  grid::popViewport()
  grid::grid.group(grid::circleGrob(gp = grid::gpar(fill = "red")), "multiply",
                   grid::rectGrob(gp = grid::gpar(fill = "gold")))
  ns <- c(d1 = "http://www.w3.org/2000/svg", xlink = "http://www.w3.org/1999/xlink")
  for (as in c("svg", "svgp")) {
    s <- ugd_render(as = as)
    x <- xml2::read_xml(s)
    groups <- xml2::xml_find_all(x, "//d1:defs/d1:g[@id]", ns)
    ids <- xml2::xml_attr(groups, "id")
    expect_length(ids, 2)
    uses <- xml2::xml_find_all(x, "//d1:use", ns)
    refs <- sub("^#", "", xml2::xml_attr(uses, "xlink:href", ns))
    expect_equal(refs, ids[c(1, 1, 2)], info = as)
    expect_true(is.na(xml2::xml_attr(uses[[1]], "transform")))
    expect_match(xml2::xml_attr(uses[[2]], "transform"), "^matrix\\(0\\.4330,")
    # blended: an isolated group, each source draw call blended and clipped
    expect_match(xml2::xml_attr(groups[[2]], "style"), "isolation: isolate")
    blended <- xml2::xml_find_all(groups[[2]], ".//d1:g[contains(@style, 'mix-blend-mode')]",
                                  ns)
    expect_length(blended, 1)
    expect_match(xml2::xml_attr(blended, "style"), "mix-blend-mode: multiply")
    expect_false(is.na(xml2::xml_attr(blended, "clip-path")))
    # the content's clip IDs are defined
    defs <- xml2::xml_attr(xml2::xml_find_all(x, "//d1:defs/d1:clipPath", ns), "id")
    cref <- regmatches(s, gregexpr("clip-path=\"url\\(#[^)]+\\)", s))[[1]]
    cref <- unique(sub("clip-path=\"url\\(#([^)]+)\\)", "\\1", cref))
    expect_true(all(cref %in% defs), info = as)
    if (as == "svg") {
      # stylesheet rules that reach the copies <use> draws
      expect_equal(xml2::xml_attr(groups, "class"), c("ug", "ug"))
      expect_match(s, ".ug line, .ug polyline", fixed = TRUE)
      expect_match(s, ".ug .iw > * { stroke-width: inherit; }", fixed = TRUE)
    } else {
      expect_match(ids, "^g[0-9]+-.+")
      expect_true(all(is.na(xml2::xml_attr(groups, "class"))))
      other <- xml2::read_xml(ugd_render(as = as))
      expect_false(any(ids %in% xml2::xml_attr(xml2::xml_find_all(other, "//d1:defs/d1:g",
                                                                    ns), "id")))
    }
  }
})

test_that("SVG falls back to over for operators CSS lacks", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  ns <- c(d1 = "http://www.w3.org/2000/svg")
  shapes <- function(op) {
    grid::grid.newpage()
    grid::grid.group(grid::circleGrob(gp = grid::gpar(fill = "red")), op,
                     grid::rectGrob(gp = grid::gpar(fill = "gold")))
    x <- xml2::read_xml(ugd_render(as = "svg"))
    g <- xml2::xml_find_first(x, "//d1:defs/d1:g[@id]", ns)
    xml2::xml_name(xml2::xml_find_all(g, ".//d1:rect|.//d1:circle", ns))
  }
  expect_equal(shapes("xor"), c("rect", "circle"))
  expect_equal(shapes("dest"), "rect")
  expect_equal(shapes("source"), "circle")
  expect_equal(shapes("clear"), character())
  expect_equal(shapes("dest.over"), c("circle", "rect"))
  # clear keeps the destination when the source draws nothing
  grid::grid.newpage()
  grid::grid.group(grid::nullGrob(), "clear", grid::rectGrob())
  x <- xml2::read_xml(ugd_render(as = "svg"))
  expect_length(xml2::xml_find_all(x, "//d1:defs/d1:g[@id]//d1:rect", ns), 1)
})

test_that("Cairo renderers composite as R's Cairo device", {
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 300, height = 100, bg = "white")
  on.exit(dev.off())
  red <- "#FF0000"
  half_red <- "#FF000080"
  blue <- "#0000FF"
  # per cell: a destination square (left two thirds) and a source square
  # (right two thirds)
  cell <- function(i, op, src_col = red, dst_col = blue) {
    grid::pushViewport(grid::viewport(x = (i - 0.5) / 6, width = 1 / 6))
    grid::grid.group(
      grid::rectGrob(x = 2 / 3, width = 2 / 3, gp = grid::gpar(fill = src_col, col = NA)), op,
      grid::rectGrob(x = 1 / 3, width = 2 / 3, gp = grid::gpar(fill = dst_col, col = NA)))
    grid::popViewport()
  }
  grid::grid.newpage()
  cell(1, "xor")
  cell(2, "clear")
  cell(3, "source")
  cell(4, "atop", half_red)
  cell(5, "multiply")
  cell(6, "soft.light", red, "#808080")
  for (zoom in c(1, 2)) {
    img <- png::readPNG(ugd_render(as = "png", zoom = zoom))
    px <- function(cell, third) img[50, round((cell - 1) * 50 + third * 50 / 3 - 25 / 3), 1:3]
    white <- c(1, 1, 1)
    # xor: the overlap is cleared
    expect_equal(px(1, 1), c(0, 0, 1))
    expect_equal(px(1, 2), white)
    expect_equal(px(1, 3), c(1, 0, 0))
    # clear and source clear what they do not draw (R >= 4.3)
    expect_equal(px(2, 1), white)
    expect_equal(px(2, 2), white)
    expect_equal(px(3, 1), white)
    expect_equal(px(3, 2), c(1, 0, 0))
    # atop: the source only over the destination
    expect_equal(px(4, 1), c(0, 0, 1))
    expect_equal(px(4, 2), c(0.5, 0, 0.5), tolerance = 0.01)
    expect_equal(px(4, 3), white)
    # multiply
    expect_equal(px(5, 2), c(0, 0, 0))
    # soft light of red on grey (W3C, as Cairo)
    g <- 128 / 255
    expect_equal(px(6, 2), c(sqrt(g), g * g, g * g), tolerance = 0.02)
  }
  expect_gt(length(ugd_render(as = "pdf")), 0)
})

test_that("Cairo renderers draw transformed groups", {
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 200, height = 100, bg = "white")
  on.exit(dev.off())
  grid::grid.newpage()
  ref <- define_group(function() {
    grid::grid.rect(10, 90, 20, 20, default.units = "bigpts", just = c(0, 1),
                    gp = grid::gpar(fill = "black", col = NA))
  })
  # moved right by 100, scaled by 2 about the origin
  use_group(ref, matrix(c(2, 0, 100, 0, 2, 0, 0, 0, 1), 3))
  # an inverted scale draws nothing (and does not break what follows)
  use_group(ref, matrix(c(0, 0, 0, 0, 0, 0, 0, 0, 1), 3))
  grid::grid.rect(190, 5, 10, 10, default.units = "bigpts", just = c(1, 0),
                  gp = grid::gpar(fill = "red", col = NA))
  # (not replayed: the device calls are not on the display list)
  for (scale in c(1, 2)) {
    img <- png::readPNG(ugd_render(as = "png", width = 200 * scale, height = 100 * scale,
                                   zoom = scale))
    px <- function(x, y) img[y * scale, x * scale, 1]
    expect_equal(px(15, 15), 1)    # not drawn untransformed
    expect_lt(px(125, 25), 0.05)   # (10..30, 10..30) * 2 + (100, 0)
    expect_lt(px(155, 55), 0.05)
    expect_equal(px(165, 65), 1)
    expect_equal(img[90 * scale, 185 * scale, 1:3], c(1, 0, 0))
  }
})

test_that("TikZ transforms groups through scopes", {
  ugd(width = 200, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  ref <- define_group(function() grid::grid.rect(gp = grid::gpar(fill = "red")))
  use_group(ref, matrix(c(2, 0.5, 10, 0, 1, 20, 0, 0, 1), 3))
  tex <- ugd_render(as = "tikz")
  expect_match(tex, "\\begin{scope}[transform canvas={cm={2.0000,0.0000,-0.5000,1.0000,(10.00,20.00)}}]",
               fixed = TRUE)
  expect_match(tex, "(0.00,0.00) rectangle (200.00,100.00);", fixed = TRUE)
})

test_that("clear and source clear outside a raster too", {
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 200, height = 100, bg = "white")
  on.exit(dev.off())
  grid::grid.newpage()
  red <- function(x) {
    grid::rasterGrob(matrix("red"), x = x, y = 0.25, width = 0.1, height = 0.2,
                     interpolate = FALSE)
  }
  blue <- grid::rectGrob(gp = grid::gpar(fill = "blue", col = NA))
  grid::grid.group(red(0.25), "source", blue, vp = grid::viewport(x = 0.25, width = 0.5))
  grid::grid.group(red(0.25), "clear", blue, vp = grid::viewport(x = 0.75, width = 0.5))
  img <- png::readPNG(ugd_render(as = "png"))
  expect_equal(img[75, 25, 1:3], c(1, 0, 0))   # the raster
  expect_equal(img[25, 50, 1:3], c(1, 1, 1))   # the destination is cleared
  expect_equal(img[75, 125, 1:3], c(1, 1, 1))
  expect_equal(img[25, 150, 1:3], c(1, 1, 1))
})

# Partly covered pixels across the middle row of the first 8-bit image (an
# alpha mask) of a PDF.
pdf_edge_pixels <- function(pdf) {
  num <- function(head, key) {
    m <- regmatches(head, regexpr(paste0("/", key, " [0-9]+"), head, useBytes = TRUE))
    as.integer(sub(paste0("/", key, " "), "", m[length(m)], fixed = TRUE))
  }
  for (a in grepRaw("/BitsPerComponent 8", pdf, all = TRUE)) {
    b <- pdf[max(1, a - 300):a]
    head <- rawToChar(b[b != as.raw(0)])
    w <- num(head, "Width")
    h <- num(head, "Height")
    s <- grepRaw("stream", pdf, offset = a) + 6
    if (pdf[s] == as.raw(13)) s <- s + 1
    if (pdf[s] == as.raw(10)) s <- s + 1
    e <- grepRaw("endstream", pdf, offset = s) - 1
    px <- as.integer(memDecompress(pdf[s:e], "gzip"))
    if (length(px) < w * h) next
    row <- px[(h %/% 2) * w + seq_len(w)]
    return(sum(row > 10 & row < 245))
  }
  NA
}

test_that("PDF draws groups inside a group drawn in pixels at its resolution", {
  skip_if_not("pdf" %in% ugd_renderers()$id)
  ugd(width = 100, height = 100, bg = "white")
  on.exit(dev.off())
  grid::grid.newpage()
  # xor: drawn in pixels (300 dpi); the square in a group of its own
  inner <- grid::groupGrob(grid::rectGrob(width = 0.5, height = 0.5,
                                          gp = grid::gpar(fill = "black", col = NA)))
  grid::grid.group(inner, "xor")
  # one partly covered pixel per edge, not an edge scaled up from 72 dpi
  expect_lte(pdf_edge_pixels(ugd_render(as = "pdf")), 2)
})

test_that("PDF does not reuse tiles drawn in pixels for vector drawing", {
  skip_if_not("pdf" %in% ugd_renderers()$id)
  ugd(width = 200, height = 100, bg = "white")
  on.exit(dev.off())
  images <- function(both) {
    grid::grid.newpage()
    tile <- grid::pattern(grid::circleGrob(r = 0.3, gp = grid::gpar(fill = "navy")),
                          width = grid::unit(10, "bigpts"), height = grid::unit(10, "bigpts"),
                          extend = "repeat")
    # one tile (resolved once for the viewport), first drawn for a group in
    # pixels (xor), then for one drawn in vectors
    grid::pushViewport(grid::viewport(gp = grid::gpar(fill = tile)))
    grid::grid.group(grid::rectGrob(x = 0.25, width = 0.4), "xor")
    if (both) grid::grid.group(grid::rectGrob(x = 0.75, width = 0.4), "over")
    length(grepRaw("/Subtype /Image", ugd_render(as = "pdf"), all = TRUE))
  }
  expect_equal(images(TRUE), images(FALSE))
})
