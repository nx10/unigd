# Clipping paths (R >= 4.1 graphics engine definitions).

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

# Clip of a draw call.
clip_of <- function(doc, dc) Filter(function(c) c$id == dc$clip_id, doc$clips)[[1]]

set_clip <- function(fun, ref = NULL, rule = "winding") {
  grDevices:::.setClipPath(grDevices:::.clipPath(fun, rule), ref)
}

circle_page <- function() {
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(clip = grid::circleGrob(r = 0.25)))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::popViewport()
}

test_that("the device reports clipping paths", {
  ugd()
  on.exit(dev.off())
  expect_true(dev.capabilities()$clippingPaths)
})

test_that("setClipPath returns the lowest free index and releaseClipPath frees it", {
  ugd()
  on.exit(dev.off())
  release <- function(ref) unigd:::unigd_test_release_clip_path_(dev.cur(), ref)
  f <- function() grid::grid.rect()
  expect_equal(set_clip(f), 0L)
  expect_equal(set_clip(f), 1L)
  expect_equal(set_clip(f), 2L)
  release(1L)
  expect_equal(set_clip(f), 1L)
  # reusing a path gives no new reference (as R's Cairo device)
  expect_null(set_clip(f, 0L))
  release(c(0L, 1L))
  expect_warning(release(0L), "non-existent clipping path")
  expect_warning(release(7L), "non-existent clipping path")
  # a released path is recorded again at its index
  expect_warning(expect_null(set_clip(f, 1L)), "reuse non-existent clipping path")
  expect_silent(release(1L))
  # NULL releases all
  release(NULL)
  expect_warning(release(2L), "non-existent clipping path")
  expect_equal(set_clip(f), 0L)
})

test_that("clipping paths are written to JSON with their rule and outlines", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  shape <- grid::gTree(children = grid::gList(
    grid::rectGrob(0.25, 0.5, 0.2, 0.4),
    grid::circleGrob(0.6, 0.5, r = 0.1),
    grid::linesGrob(c(0.7, 0.9, 0.8), c(0.1, 0.1, 0.3)),
    grid::segmentsGrob(0, 0, 1, 1),
    grid::textGrob("ignored")))
  grid::pushViewport(grid::viewport(clip = grid::as.path(shape, rule = "evenodd")))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::popViewport()
  grid::grid.circle(r = 0.1)
  doc <- json_doc()
  dc <- doc$draw_calls
  expect_equal(vapply(dc, function(d) d$type, ""), c("rect", "circle"))
  clip <- clip_of(doc, dc[[1]])
  # the rect of a path clip is the page
  expect_equal(c(clip$x, clip$y, clip$w, clip$h), c(0, 0, 300, 200))
  expect_equal(clip$path$rule, "evenodd")
  outlines <- clip$path$outlines
  # lines and text add nothing
  expect_equal(vapply(outlines, function(d) d$type, ""), c("polygon", "circle", "polyline"))
  # a rect is a polygon with its corners in the order R gives them
  pts <- vapply(outlines[[1]]$points, function(p) c(p[[1]], p[[2]]), c(0, 0))
  expect_equal(pts, matrix(c(45, 140, 105, 140, 105, 60, 45, 60), 2))
  expect_equal(c(outlines[[2]]$x, outlines[[2]]$y, outlines[[2]]$r), c(180, 100, 20))
  # geometry only
  expect_equal(names(outlines[[2]]), c("type", "x", "y", "r"))
  expect_equal(names(outlines[[3]]), c("type", "points"))
  # drawing after the viewport is popped is clipped to the page again
  expect_null(clip_of(doc, dc[[2]])$path)
})

test_that("plots without clipping paths have no clipping path output", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(width = 0.5, clip = "on"))
  grid::grid.circle(gp = grid::gpar(fill = "red"))
  expect_false(grepl("\"path\"", ugd_render(as = "json"), fixed = TRUE))
  for (as in c("svg", "svgp")) {
    expect_false(grepl("clip-rule", ugd_render(as = as), fixed = TRUE), info = as)
  }
})

test_that("a clipping path replaces the clip rectangle and the other way round", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(width = 0.5, clip = "on"))
  grid::pushViewport(grid::viewport(clip = grid::circleGrob(r = 0.4)))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::pushViewport(grid::viewport(height = 0.5, clip = "on"))
  grid::grid.rect(gp = grid::gpar(fill = "blue"))
  grid::popViewport()
  grid::grid.rect(gp = grid::gpar(fill = "green"))
  grid::popViewport()
  grid::grid.rect(gp = grid::gpar(fill = "gold"))
  doc <- json_doc()
  clips <- lapply(doc$draw_calls, function(d) clip_of(doc, d))
  has_path <- vapply(clips, function(c) !is.null(c$path), TRUE)
  expect_equal(has_path, c(TRUE, FALSE, TRUE, FALSE))
  expect_equal(c(clips[[2]]$x, clips[[2]]$y, clips[[2]]$w, clips[[2]]$h), c(75, 50, 150, 100))
  # popping back reuses the path: the same clip
  expect_identical(doc$draw_calls[[1]]$clip_id, doc$draw_calls[[3]]$clip_id)
  expect_length(Filter(function(c) !is.null(c$path), doc$clips), 1)
  expect_equal(c(clips[[4]]$x, clips[[4]]$w), c(75, 150))
})

test_that("a clipping path in a tiling pattern clips the tile", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  tile <- grid::rectGrob(gp = grid::gpar(fill = "navy"),
                         vp = grid::viewport(clip = grid::circleGrob(r = 0.4)))
  grid::grid.rect(gp = grid::gpar(fill = grid::pattern(
    tile, width = grid::unit(50, "bigpts"), height = grid::unit(40, "bigpts"))))
  doc <- json_doc()
  p <- doc$patterns[[1]]
  expect_equal(clip_of(p, p$draw_calls[[1]])$path$outlines[[1]]$type, "circle")
  expect_length(Filter(function(c) !is.null(c$path), doc$clips), 0)
  expect_null(clip_of(doc, doc$draw_calls[[1]])$path)
})

test_that("an error in a clipping path keeps the page drawing", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  bad <- grid::gTree(children = grid::gList(grid::circleGrob()), cl = "badclipgrob")
  makeContent.badclipgrob <- function(x) stop("clip failed")
  registerS3method("makeContent", "badclipgrob", makeContent.badclipgrob,
                   envir = asNamespace("grid"))
  expect_error(grid::pushViewport(grid::viewport(clip = bad)), "clip failed")
  grid::grid.circle(gp = grid::gpar(fill = "blue"))
  doc <- json_doc()
  expect_equal(vapply(doc$draw_calls, function(d) d$type, ""), c("rect", "circle"))
  expect_length(Filter(function(c) !is.null(c$path), doc$clips), 0)
})

test_that("a clipping path error at top level drops the failed drawing", {
  skip_on_wasm("starts R subprocesses")
  # R cleans up (GEonExit) before the C++ frames of the clipping path unwind;
  # run in a script so the error reaches top level.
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
    "registerS3method('drawDetails', 'unigd_clip_fail', function(x, recording) {",
    "  grid::grid.circle(r = 0.1)",
    "  stop('clip failed')",
    "}, envir = asNamespace('grid'))",
    "# the rect is drawn before the clipping path of the viewport fails",
    "grid::grid.draw(grid::gTree(children = grid::gList(grid::rectGrob(),",
    "  grid::rectGrob(vp = grid::viewport(clip = grid::grob(cl = 'unigd_clip_fail'))))))",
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
    "cat('paths', sum(vapply(doc()$clips, function(c) !is.null(c$path), TRUE)), '\\n')"
  ), script)
  out <- suppressWarnings(system2(file.path(R.home("bin"), "Rscript"), shQuote(script),
                                  stdout = TRUE, stderr = TRUE))
  line <- function(key) {
    l <- grep(paste0("^", key, " "), out, value = TRUE)
    if (length(l) == 0) return(NA_character_)
    trimws(sub(paste0("^", key, " "), "", l[1]))
  }
  expect_match(paste(out, collapse = "\n"), "clip failed", fixed = TRUE)
  # not busy: a client render right after the error replays at its size
  expect_equal(line("served"), "TRUE")
  # the page matches its replay
  expect_equal(line("page"), "circle")
  expect_equal(line("replay"), "circle")
  expect_equal(line("paths"), "0")
})

test_that("the device counts as drawing while a clipping path is recorded", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  grid::grid.rect()
  st <- new.env()
  set_clip(function() {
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

test_that("clipping paths survive release, replay at a new size and page removal", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  path_of <- function(doc) Filter(function(c) !is.null(c$path), doc$clips)[[1]]$path
  circle_page()
  # the next page releases all clipping paths (grid.newpage()), the first page
  # keeps its own
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(clip = grid::rectGrob(width = 0.5)))
  grid::grid.rect(gp = grid::gpar(fill = "blue"))
  expect_equal(path_of(json_doc(page = 1))$outlines[[1]]$type, "circle")
  expect_equal(path_of(json_doc(page = 2))$outlines[[1]]$type, "polygon")

  # replays at a new size record the paths again
  big <- json_doc(page = 1, width = 600, height = 400)
  expect_equal(path_of(big)$outlines[[1]]$r, 100)
  expect_true(!is.null(clip_of(big, big$draw_calls[[1]])$path))

  # removing the newest page replays the one before it
  ugd_remove(page = 2)
  doc <- json_doc(width = 300, height = 200)
  expect_equal(path_of(doc)$outlines[[1]]$r, 50)

  # an older page keeps its paths when a later one is removed
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(clip = grid::circleGrob(r = 0.1)))
  grid::grid.rect()
  ugd_remove(page = 2)
  expect_equal(path_of(json_doc(page = 1))$outlines[[1]]$r, 50)
  for (as in intersect(c("png", "svg", "svgp", "pdf", "tikz"), ugd_renderers()$id)) {
    expect_gt(length(ugd_render(page = 1, as = as)), 0)
  }
})

test_that("a render keeps its clipping paths while drawing goes on", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  circle_page()
  before <- ugd_render(as = "json")
  grid::pushViewport(grid::viewport(clip = grid::rectGrob(width = 0.2)))
  grid::grid.rect()
  expect_length(Filter(function(c) !is.null(c$path), json_doc()$clips), 2)
  b <- jsonlite::fromJSON(before, simplifyVector = FALSE)
  expect_length(Filter(function(c) !is.null(c$path), b$clips), 1)
})

test_that("SVG defines clipping paths with their rule and refers to them", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  shape <- grid::gTree(children = grid::gList(
    grid::circleGrob(0.4, r = 0.2), grid::circleGrob(0.6, r = 0.2)))
  grid::pushViewport(grid::viewport(clip = grid::as.path(shape, rule = "evenodd")))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::popViewport()
  grid::pushViewport(grid::viewport(clip = grid::rectGrob(width = 0.5)))
  grid::grid.rect(gp = grid::gpar(fill = "blue"))
  ns <- c(d1 = "http://www.w3.org/2000/svg")
  for (as in c("svg", "svgp")) {
    s <- ugd_render(as = as)
    x <- xml2::read_xml(s)
    paths <- xml2::xml_find_all(x, "//d1:defs/d1:clipPath/d1:path", ns)
    expect_equal(xml2::xml_attr(paths, "clip-rule"), c("evenodd", "nonzero"), info = as)
    # circles as two arcs, a rect as a closed polygon
    expect_match(xml2::xml_attr(paths[[1]], "d"), "^M160.00,100.00A40.00,40.00 0 1,1 80.00,100.00A")
    expect_equal(xml2::xml_attr(paths[[2]], "d"),
                 "M75.00,200.00L225.00,200.00L225.00,0.00L75.00,0.00Z", info = as)
    ids <- xml2::xml_attr(xml2::xml_find_all(x, "//d1:defs/d1:clipPath", ns), "id")
    refs <- regmatches(s, gregexpr("url\\(#([^)]+)\\)", s))[[1]]
    refs <- unique(sub("url\\(#([^)]+)\\)", "\\1", refs))
    expect_true(all(refs %in% ids), info = as)
    cid <- xml2::xml_attr(xml2::xml_parent(paths), "id")
    expect_true(all(cid %in% refs), info = as)
    if (as == "svgp") {
      expect_match(cid, "^c[0-9]+-.+")
      other <- xml2::read_xml(ugd_render(as = as))
      expect_false(identical(cid, xml2::xml_attr(xml2::xml_parent(
        xml2::xml_find_all(other, "//d1:defs/d1:clipPath/d1:path", ns)), "id")))
    }
  }
})

test_that("Cairo renderers clip to paths as R's Cairo device", {
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 200, height = 100, bg = "white")
  on.exit(dev.off())
  grid::grid.newpage()
  # A rect and a circle: R's Cairo device adds the rect against the circle's
  # direction, so the winding rule leaves their overlap out.
  shape <- grid::gTree(children = grid::gList(
    grid::rectGrob(0.3, 0.5, 0.4, 0.8), grid::circleGrob(0.45, 0.5, r = 0.2)))
  grid::pushViewport(grid::viewport(clip = grid::as.path(shape, rule = "winding")))
  grid::grid.rect(gp = grid::gpar(col = NA, fill = "black"))
  img <- png::readPNG(ugd_render(as = "png"))
  px <- function(x, y) img[y, x, 1]
  expect_lt(px(40, 50), 0.1)   # rect only
  expect_gt(px(85, 50), 0.9)   # overlap
  expect_lt(px(105, 50), 0.1)  # circle only
  expect_gt(px(190, 50), 0.9)  # outside
})

test_that("TikZ clips to paths", {
  ugd(width = 200, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  shape <- grid::gTree(children = grid::gList(
    grid::rectGrob(0.3, 0.5, 0.4, 0.8), grid::circleGrob(0.45, 0.5, r = 0.2)))
  grid::pushViewport(grid::viewport(clip = grid::as.path(shape, rule = "evenodd")))
  grid::grid.rect()
  tex <- ugd_render(as = "tikz")
  # \clip takes no options, the scope has the fill rule
  expect_match(tex, "\\begin{scope}[even odd rule]\\clip (20.00,90.00) -- (100.00,90.00) -- (100.00,10.00) -- (20.00,10.00) -- cycle (90.00,50.00) circle (20.00);",
               fixed = TRUE)
})

test_that("a clipping path set while one is recorded is ignored", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  d <- dev.cur()
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  inner <- grDevices:::.clipPath(function() grid::grid.rect(width = 0.1), "winding")
  st <- new.env()
  # R's graphics engine ignores it (as for R's Cairo device) ...
  expect_warning(set_clip(function() {
    grid::grid.circle(r = 0.2)
    st$engine <- grDevices:::.setClipPath(inner, NULL)
  }), "Clipping path ignored")
  # ... and so does the device, called directly
  set_clip(function() {
    grid::grid.circle(r = 0.3)
    st$device <- unigd_test_set_clip_path_(d, inner, NULL)
  })
  expect_null(st$engine)
  expect_null(st$device)
  grid::grid.circle(gp = grid::gpar(fill = "blue"))
  doc <- json_doc()
  # each path has only its own outlines, and the page only the outer paths
  paths <- Filter(function(c) !is.null(c$path), doc$clips)
  expect_equal(vapply(paths, function(c) c$path$outlines[[1]]$r, 0), c(40, 60))
  expect_equal(lengths(lapply(paths, function(c) c$path$outlines)), c(1, 1))
  dc <- doc$draw_calls
  expect_equal(vapply(dc, function(d) d$type, ""), c("rect", "circle"))
  expect_null(clip_of(doc, dc[[1]])$path)
  expect_equal(clip_of(doc, dc[[2]])$path$outlines[[1]]$r, 60)
})

test_that("TikZ draws with the nonzero rule inside an evenodd clipping path", {
  ugd(width = 200, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  shape <- grid::gTree(children = grid::gList(
    grid::circleGrob(0.4, r = 0.3), grid::circleGrob(0.6, r = 0.3)))
  grid::pushViewport(grid::viewport(clip = grid::as.path(shape, rule = "evenodd")))
  # a self-intersecting polygon, filled with the winding rule
  grid::grid.polygon(c(0.5, 0.62, 0.3, 0.7, 0.38), c(0.95, 0.05, 0.6, 0.6, 0.05),
                     gp = grid::gpar(fill = "black"))
  grid::popViewport()
  grid::grid.rect(width = 0.1)
  tex <- ugd_render(as = "tikz")
  expect_match(tex, "circle (30.00);\n\\begin{scope}[nonzero rule]\n\\draw[fill=", fixed = TRUE)
  expect_false(grepl("\\draw[even odd rule", tex, fixed = TRUE))
  count <- function(p) lengths(regmatches(tex, gregexpr(p, tex, fixed = TRUE)))
  expect_equal(count("\\begin{scope}"), count("\\end{scope}"))
  expect_match(tex, "\\end{scope}\\end{scope}\\begin{scope}\\clip", fixed = TRUE)
})
