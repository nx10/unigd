# Masks (R >= 4.1 graphics engine definitions; luminance masks R >= 4.2).

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

set_mask <- function(fun, ref = NULL, type = "alpha") {
  grDevices:::.setMask(if (is.null(fun)) NULL else grDevices:::.mask(fun, type), ref)
}

types <- function(dcs) vapply(dcs, function(d) d$type, "")
masks_of <- function(dcs) vapply(dcs, function(d) if (is.null(d$mask)) NA_integer_ else d$mask, 0L)

circle_mask_page <- function(r = 0.25) {
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(r = r,
    gp = grid::gpar(fill = "black", col = NA))))
  grid::grid.rect(gp = grid::gpar(fill = "red", col = NA))
  grid::popViewport()
}

test_that("the device reports alpha and luminance masks", {
  ugd()
  on.exit(dev.off())
  expect_equal(dev.capabilities()$masks, c("alpha", "luminance"))
})

test_that("setMask and releaseMask follow R's Cairo device", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  release <- function(ref) unigd:::unigd_test_release_mask_(dev.cur(), ref)
  grid::grid.newpage()
  f <- function() grid::grid.rect(gp = grid::gpar(fill = "black"))
  # the lowest free index
  expect_equal(set_mask(f), 0L)
  expect_equal(set_mask(f), 1L)
  expect_equal(set_mask(f), 2L)
  release(1L)
  expect_equal(set_mask(f), 1L)
  # reusing a mask gives its reference again and records nothing
  n <- 0
  g <- function() {
    n <<- n + 1
    f()
  }
  expect_equal(set_mask(g, 0L), 0L)
  expect_equal(n, 0)
  # a released mask is recorded again, at the lowest free index (no warning)
  release(c(0L, 2L))
  expect_silent(expect_equal(set_mask(g, 2L), 0L))
  expect_equal(n, 1)
  expect_warning(release(2L), "non-existent mask")
  expect_warning(release(7L), "non-existent mask")
  # a negative reference sets no mask
  expect_equal(set_mask(f, -1L), -1L)
  grid::grid.circle()
  # NULL sets no mask
  expect_equal(set_mask(f, 0L), 0L)
  grid::grid.circle()
  expect_null(set_mask(NULL))
  grid::grid.circle()
  # releasing all ends masking
  expect_equal(set_mask(f, 0L), 0L)
  grid::grid.circle()
  release(NULL)
  grid::grid.circle()
  expect_warning(release(0L), "non-existent mask")
  expect_equal(set_mask(f), 0L)
  expect_equal(masks_of(json_doc()$draw_calls), c(NA, 0L, NA, 0L, NA))
})

test_that("masks are written to JSON with their type and content", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "gold"))
  lum <- grid::as.mask(grid::circleGrob(r = 0.2, gp = grid::gpar(fill = "white")),
                       "luminance")
  grid::pushViewport(grid::viewport(mask = lum))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::grid.segments()
  grid::popViewport()
  grid::pushViewport(grid::viewport(mask = grid::rectGrob(width = 0.5, gp = grid::gpar(
    fill = grid::linearGradient(c("black", "transparent"))))))
  grid::grid.text("masked")
  grid::popViewport()
  grid::grid.circle()
  doc <- json_doc()
  dc <- doc$draw_calls
  expect_equal(types(dc), c("rect", "rect", "line", "text", "circle"))
  expect_equal(masks_of(dc), c(NA, 0L, 0L, 1L, NA))
  m <- doc$masks
  expect_equal(vapply(m, function(x) x$type, ""), c("luminance", "alpha"))
  expect_equal(vapply(m, function(x) x$id, 0L), 0:1)
  # the content of a mask is a page of the device's size
  expect_equal(types(m[[1]]$draw_calls), "circle")
  expect_equal(c(m[[1]]$clips[[1]]$w, m[[1]]$clips[[1]]$h), c(300, 200))
  expect_equal(m[[1]]$draw_calls[[1]]$r, 40)
  # with its own patterns
  expect_equal(m[[2]]$patterns[[1]]$type, "linear_gradient")
  expect_equal(m[[2]]$draw_calls[[1]]$pattern, 0L)
  expect_null(doc$patterns)
})

test_that("plots without masks have no mask output", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient()))
  grid::grid.circle(gp = grid::gpar(fill = "red"))
  doc <- ugd_render(as = "json")
  expect_false(grepl("mask", doc, fixed = TRUE))
  for (as in c("svg", "svgp")) {
    expect_false(grepl("mask", ugd_render(as = as), fixed = TRUE), info = as)
  }
})

test_that("a mask is drawn with the mask in effect, and nested masks are kept", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  circle <- grid::circleGrob(r = 0.4, gp = grid::gpar(fill = "black"))
  band <- grid::rectGrob(height = 0.3, gp = grid::gpar(fill = "black"))
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = circle))
  grid::pushViewport(grid::viewport(mask = band))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::popViewport(2)
  # a mask whose content sets a mask of its own
  grid::pushViewport(grid::viewport(mask = grid::gTree(children = grid::gList(circle),
                                                       vp = grid::viewport(mask = band))))
  grid::grid.rect(gp = grid::gpar(fill = "blue"))
  grid::popViewport()
  doc <- json_doc()
  dc <- doc$draw_calls
  expect_equal(types(dc), c("rect", "rect"))
  # the band is drawn through the circle
  band_mask <- doc$masks[[dc[[1]]$mask + 1]]
  expect_equal(types(band_mask$draw_calls), "rect")
  expect_equal(band_mask$masks[[band_mask$draw_calls[[1]]$mask + 1]]$draw_calls[[1]]$type,
               "circle")
  # the circle is drawn through the band, recorded while the outer mask was
  outer <- doc$masks[[dc[[2]]$mask + 1]]
  inner <- outer$masks[[outer$draw_calls[[1]]$mask + 1]]
  expect_equal(types(outer$draw_calls), "circle")
  expect_equal(types(inner$draw_calls), "rect")
  expect_null(inner$draw_calls[[1]]$mask)
})

test_that("a mask set while a clipping path is recorded is ignored", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  d <- dev.cur()
  on.exit(dev.off())
  grid::grid.newpage()
  m <- grDevices:::.mask(function() grid::grid.rect(gp = grid::gpar(fill = "black")),
                         "alpha")
  st <- new.env()
  clip <- function(fun) {
    grDevices:::.setClipPath(grDevices:::.clipPath(fun, "winding"), NULL)
  }
  # R's graphics engine ignores it (as for R's Cairo device) ...
  expect_warning(clip(function() {
    st$engine <- grDevices:::.setMask(m, NULL)
    grid::grid.circle(r = 0.2)
  }), "Mask ignored")
  # ... and so does the device, called directly
  clip(function() {
    st$device <- unigd_test_set_mask_(d, m, NULL)
    grid::grid.circle(r = 0.3)
  })
  expect_null(st$engine)
  expect_null(st$device)
  grid::grid.rect()
  doc <- json_doc()
  expect_null(doc$masks)
  expect_null(doc$draw_calls[[1]]$mask)
})

test_that("a mask in a tiling pattern masks the tile", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  tile <- grid::rectGrob(gp = grid::gpar(fill = "navy"),
                         vp = grid::viewport(mask = grid::circleGrob(r = 0.4)))
  grid::grid.rect(gp = grid::gpar(fill = grid::pattern(
    tile, width = grid::unit(50, "bigpts"), height = grid::unit(40, "bigpts"))))
  doc <- json_doc()
  p <- doc$patterns[[1]]
  expect_equal(p$masks[[1]]$draw_calls[[1]]$type, "circle")
  expect_equal(p$draw_calls[[1]]$mask, 0L)
  expect_null(doc$masks)
  expect_null(doc$draw_calls[[1]]$mask)
})

test_that("an error in a mask keeps the page drawing", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  expect_error(set_mask(function() {
    grid::grid.circle()
    stop("mask failed")
  }), "mask failed")
  grid::grid.circle(gp = grid::gpar(fill = "blue"))
  doc <- json_doc()
  expect_equal(types(doc$draw_calls), c("rect", "circle"))
  expect_null(doc$masks)
})

test_that("a mask error at top level drops the failed drawing", {
  skip_on_wasm("starts R subprocesses")
  # R cleans up (GEonExit) before the C++ frames of the mask unwind; run in a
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
    "registerS3method('drawDetails', 'unigd_mask_fail', function(x, recording) {",
    "  grid::grid.circle(r = 0.1)",
    "  stop('mask failed')",
    "}, envir = asNamespace('grid'))",
    "# the rect is drawn before the mask of the viewport fails",
    "grid::grid.draw(grid::gTree(children = grid::gList(grid::rectGrob(),",
    "  grid::rectGrob(vp = grid::viewport(mask = grid::grob(cl = 'unigd_mask_fail'))))))",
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
    "cat('masks', length(doc()$masks), '\\n')"
  ), script)
  out <- suppressWarnings(system2(file.path(R.home("bin"), "Rscript"), shQuote(script),
                                  stdout = TRUE, stderr = TRUE))
  line <- function(key) {
    l <- grep(paste0("^", key, " "), out, value = TRUE)
    if (length(l) == 0) return(NA_character_)
    trimws(sub(paste0("^", key, " "), "", l[1]))
  }
  expect_match(paste(out, collapse = "\n"), "mask failed", fixed = TRUE)
  # not busy: a client render right after the error replays at its size
  expect_equal(line("served"), "TRUE")
  # the page matches its replay
  expect_equal(line("page"), "circle")
  expect_equal(line("replay"), "circle")
  expect_equal(line("masks"), "0")
})

test_that("the device counts as drawing while a mask is recorded", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  grid::grid.rect()
  st <- new.env()
  set_mask(function() {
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

test_that("masks survive release, replay at a new size and page removal", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  mask_r <- function(doc) doc$masks[[1]]$draw_calls[[1]]$r
  circle_mask_page()
  # the next page releases all masks (grid.newpage()), the first page keeps
  # its own
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::rectGrob(width = 0.5)))
  grid::grid.rect(gp = grid::gpar(fill = "blue"))
  expect_equal(mask_r(json_doc(page = 1)), 50)
  expect_equal(json_doc(page = 2)$masks[[1]]$draw_calls[[1]]$type, "rect")

  # replays at a new size record the masks again
  big <- json_doc(page = 1, width = 600, height = 400)
  expect_equal(mask_r(big), 100)
  expect_equal(big$draw_calls[[1]]$mask, 0L)

  # removing the newest page replays the one before it
  ugd_remove(page = 2)
  expect_equal(mask_r(json_doc(width = 300, height = 200)), 50)

  # an older page keeps its masks when a later one is removed
  circle_mask_page(0.1)
  grid::grid.newpage()
  grid::grid.rect()
  ugd_remove(page = 2)
  expect_equal(mask_r(json_doc(page = 1)), 50)
  for (as in intersect(c("png", "svg", "svgp", "pdf", "tikz"), ugd_renderers()$id)) {
    expect_gt(length(ugd_render(page = 1, as = as)), 0)
  }
})

test_that("a render keeps its masks while drawing goes on", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  circle_mask_page()
  before <- ugd_render(as = "json")
  grid::pushViewport(grid::viewport(mask = grid::rectGrob(width = 0.2)))
  grid::grid.rect()
  expect_length(json_doc()$masks, 2)
  expect_length(jsonlite::fromJSON(before, simplifyVector = FALSE)$masks, 1)
})

test_that("drawing after a replay of the open plot uses the replayed mask", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(r = 0.25)))
  grid::grid.rect()
  # the open plot is replayed at the new size and stays at it
  expect_equal(json_doc(width = 600, height = 400)$masks[[1]]$draw_calls[[1]]$r, 100)
  grid::grid.circle()
  doc <- json_doc()
  last <- doc$draw_calls[[length(doc$draw_calls)]]
  expect_equal(last$type, "circle")
  expect_equal(doc$masks[[last$mask + 1]]$draw_calls[[1]]$r, 100)
  expect_length(doc$masks, 1)
})

test_that("replays start without a mask and keep the open plot's mask", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  rect(0, 0, 1, 1, col = "red")
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(r = 0.2)))
  grid::grid.rect()
  # the older (base) plot replays without the mask
  old <- json_doc(page = 1, width = 400, height = 300)
  expect_null(old$masks)
  # drawing on the open plot is still masked
  grid::grid.circle()
  expect_equal(masks_of(json_doc(page = 2)$draw_calls), c(0L, 0L))

  # an open plot without a mask after a plot that ends with one
  set_mask(NULL)
  plot.new()
  json_doc(page = 2, width = 400, height = 300)
  rect(0, 0, 1, 1)
  doc <- json_doc(page = 3)
  expect_null(doc$masks)
  expect_equal(masks_of(doc$draw_calls), NA_integer_)
})

test_that("SVG defines masks with their type and refers to them", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(r = 0.3,
    gp = grid::gpar(fill = "black"))))
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  grid::grid.rect(width = 0.5, gp = grid::gpar(fill = "red"))
  grid::popViewport()
  lum <- grid::as.mask(grid::rectGrob(width = 0.5, gp = grid::gpar(fill = "white")),
                       "luminance")
  grid::pushViewport(grid::viewport(mask = lum))
  grid::grid.text("luminance")
  ns <- c(d1 = "http://www.w3.org/2000/svg")
  for (as in c("svg", "svgp")) {
    s <- ugd_render(as = as)
    x <- xml2::read_xml(s)
    masks <- xml2::xml_find_all(x, "//d1:defs/d1:mask", ns)
    expect_equal(xml2::xml_attr(masks, "mask-type"), c("alpha", "luminance"), info = as)
    expect_equal(xml2::xml_attr(masks, "maskUnits"), c("userSpaceOnUse", "userSpaceOnUse"))
    expect_equal(xml2::xml_attr(masks, "width"), c("300.00", "300.00"))
    ids <- xml2::xml_attr(masks, "id")
    # each masked draw call is masked on its own (not in a style group)
    masked <- xml2::xml_find_all(x, "//d1:g[@mask]", ns)
    expect_length(masked, 3)
    refs <- sub("url\\(#([^)]+)\\)", "\\1", xml2::xml_attr(masked, "mask"))
    expect_equal(refs, ids[c(1, 1, 2)], info = as)
    expect_equal(xml2::xml_name(xml2::xml_children(masked[[1]])), "rect")
    # the content's clip IDs are defined
    defs <- xml2::xml_attr(xml2::xml_find_all(x, "//d1:defs/d1:clipPath", ns), "id")
    cref <- regmatches(s, gregexpr("clip-path=\"url\\(#[^)]+\\)", s))[[1]]
    cref <- unique(sub("clip-path=\"url\\(#([^)]+)\\)", "\\1", cref))
    expect_true(all(cref %in% defs), info = as)
    if (as == "svgp") {
      expect_match(ids, "^m[0-9]+-.+")
      other <- xml2::read_xml(ugd_render(as = as))
      expect_false(any(ids %in% xml2::xml_attr(xml2::xml_find_all(other, "//d1:defs/d1:mask",
                                                                    ns), "id")))
    }
  }
})

test_that("Cairo renderers mask with alpha and luminance", {
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 200, height = 100, bg = "white")
  on.exit(dev.off())
  grid::grid.newpage()
  # left: black and half transparent black; right: white and grey on black
  alpha <- grid::gTree(children = grid::gList(
    grid::rectGrob(0.125, 0.5, 0.25, 1, gp = grid::gpar(fill = "black", col = NA)),
    grid::rectGrob(0.375, 0.5, 0.25, 1, gp = grid::gpar(fill = "#00000080", col = NA))))
  lum <- grid::gTree(children = grid::gList(
    grid::rectGrob(gp = grid::gpar(fill = "black", col = NA)),
    grid::rectGrob(0.625, 0.5, 0.25, 1, gp = grid::gpar(fill = "white", col = NA)),
    grid::rectGrob(0.875, 0.5, 0.25, 1, gp = grid::gpar(fill = "grey50", col = NA)),
    grid::rectGrob(0.5, 0.1, 1, 0.2, gp = grid::gpar(fill = "red", col = NA))))
  grid::pushViewport(grid::viewport(mask = alpha))
  grid::grid.rect(gp = grid::gpar(fill = "black", col = NA))
  grid::popViewport()
  grid::pushViewport(grid::viewport(mask = grid::as.mask(lum, "luminance")))
  grid::grid.rect(gp = grid::gpar(fill = "black", col = NA))
  grid::popViewport()
  for (zoom in c(1, 2)) {
    img <- png::readPNG(ugd_render(as = "png", zoom = zoom))
    px <- function(x, y) img[y, x, 1]
    expect_lt(px(25, 50), 0.05)              # alpha 1
    expect_equal(px(75, 50), 0.5, tolerance = 0.02)   # alpha 0.5
    expect_lt(px(125, 50), 0.05)             # white
    expect_equal(px(175, 50), 0.5, tolerance = 0.03)  # grey50
    # red: the luminance of its colour (with the coefficients of SVG)
    expect_equal(px(125, 95), 1 - 0.2125, tolerance = 0.02)
  }
  expect_gt(length(ugd_render(as = "pdf")), 0)
})

test_that("TikZ draws masked shapes unmasked", {
  ugd(width = 200, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(r = 0.2)))
  grid::grid.rect(width = 0.5, gp = grid::gpar(fill = "red"))
  tex <- ugd_render(as = "tikz")
  expect_match(tex, "(50.00,0.00) rectangle (150.00,100.00);", fixed = TRUE)
})
