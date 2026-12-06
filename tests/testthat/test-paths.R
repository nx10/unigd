# Stroking and filling paths: stroke(), fill() and fillStroke() (R >= 4.2).

json_doc <- function(...) {
  jsonlite::fromJSON(ugd_render(as = "json", ...), simplifyVector = FALSE)
}

types <- function(dcs) vapply(dcs, function(d) d$type, "")
outline_types <- function(dc) vapply(dc$path$outlines, function(o) o$type, "")

shapes <- function() {
  grid::gTree(children = grid::gList(
    grid::rectGrob(0.2, 0.5, 0.2, 0.4, gp = grid::gpar(col = "red", lwd = 9)),
    grid::circleGrob(0.5, 0.5, r = 0.1),
    grid::linesGrob(c(0.7, 0.8, 0.9), c(0.3, 0.7, 0.3)),
    grid::segmentsGrob(0.1, 0.1, 0.9, 0.1),
    grid::pathGrob(c(0.1, 0.3, 0.3, 0.1), c(0.8, 0.8, 0.9, 0.9)),
    grid::textGrob("no text"),
    grid::rasterGrob(matrix(1))))
}

test_that("stroke, fill and fillStroke record the outlines with the path's gc", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.stroke(shapes(), gp = grid::gpar(col = "blue", lwd = 2, fill = "gold"))
  grid::grid.fill(shapes(), rule = "evenodd", gp = grid::gpar(col = "blue", fill = "gold"))
  grid::grid.fillStroke(shapes(), gp = grid::gpar(col = "blue", fill = "gold"))
  doc <- json_doc()
  dc <- doc$draw_calls
  expect_equal(types(dc), rep("stroke_fill", 3))
  # the outlines of the shapes, in order; text and rasters add nothing
  expect_equal(outline_types(dc[[1]]),
               c("polygon", "circle", "polyline", "polyline", "polygon"))
  rect <- vapply(dc[[1]]$path$outlines[[1]]$points, function(p) unlist(p), c(0, 0))
  # the corners in the order R's Cairo device adds them
  expect_equal(rect[, 1], c(30, 140))
  expect_equal(rect[, 2], c(90, 140))
  # stroke: the line only; fill: the fill only; fillStroke: both
  expect_equal(dc[[1]]$line$col, "#0000FF")
  expect_equal(dc[[1]]$line$lwd, 2)
  expect_equal(dc[[1]]$fill, "#00000000")
  expect_equal(dc[[2]]$line$col, "#00000000")
  expect_equal(dc[[2]]$fill, "#FFD700")
  expect_equal(c(dc[[3]]$line$col, dc[[3]]$fill), c("#0000FF", "#FFD700"))
  # the fill rule
  expect_equal(vapply(dc, function(d) d$path$rule, ""), c("winding", "evenodd", "winding"))
})

test_that("a filled path keeps its pattern after grid releases it", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.fill(grid::circleGrob(), gp = grid::gpar(fill = grid::linearGradient()))
  grid::grid.rect(gp = grid::gpar(fill = grid::radialGradient()))
  doc <- json_doc()
  expect_equal(doc$draw_calls[[1]]$pattern, 0L)
  expect_equal(vapply(doc$patterns, function(p) p$type, ""),
               c("linear_gradient", "radial_gradient"))
})

test_that("paths are masked and clipped like other shapes", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(mask = grid::circleGrob(), clip = "on", width = 0.5))
  grid::grid.fillStroke(grid::circleGrob(r = 0.4), gp = grid::gpar(fill = "red"))
  doc <- json_doc()
  dc <- doc$draw_calls[[1]]
  expect_equal(dc$mask, 0L)
  expect_equal(doc$clips[[dc$clip_id + 1]]$w, 150)
})

test_that("a path drawn while one is recorded is ignored", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  d <- dev.cur()
  on.exit(dev.off())
  grid::grid.newpage()
  inner <- grid::strokeGrob(grid::rectGrob())
  # R's graphics engine ignores it ...
  expect_warning(grid::grid.fill(grid::gTree(children = grid::gList(grid::circleGrob(),
                                                                    inner))),
                 "Stroke ignored")
  # ... and so does the device, called directly
  registerS3method("drawDetails", "unigd_direct_stroke", function(x, recording) {
    unigd:::unigd_test_stroke_(d, function() grid::grid.rect())
  }, envir = asNamespace("grid"))
  grid::grid.fill(grid::gTree(children = grid::gList(grid::circleGrob(r = 0.2),
    grid::grob(cl = "unigd_direct_stroke"))))
  doc <- json_doc()
  expect_equal(types(doc$draw_calls), c("stroke_fill", "stroke_fill"))
  expect_equal(outline_types(doc$draw_calls[[1]]), "circle")
  expect_equal(outline_types(doc$draw_calls[[2]]), "circle")
})

test_that("an error in a path keeps the page drawing", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "red"))
  registerS3method("drawDetails", "unigd_path_fail", function(x, recording) {
    grid::grid.circle()
    stop("path failed")
  }, envir = asNamespace("grid"))
  expect_error(grid::grid.stroke(grid::grob(cl = "unigd_path_fail")), "path failed")
  grid::grid.circle(gp = grid::gpar(fill = "blue"))
  doc <- json_doc()
  expect_equal(types(doc$draw_calls), c("rect", "circle"))
})

test_that("the device counts as drawing while a path is recorded", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  grid::grid.rect()
  st <- new.env()
  registerS3method("drawDetails", "unigd_path_poll", function(x, recording) {
    unigd_test_call_start_(d, "render", 333, 222)
    st$served <- unigd_test_call_poll_(2000)
    grid::grid.rect()
  }, envir = asNamespace("grid"))
  grid::grid.stroke(grid::grob(cl = "unigd_path_poll"))
  res <- unigd_test_call_finish_()
  expect_true(st$served)
  expect_true(res$ok)
  expect_match(res$output, 'width="400.00"', fixed = TRUE)
})

test_that("paths survive replay at a new size", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.fill(grid::circleGrob(r = 0.25))
  grid::grid.newpage()
  grid::grid.rect()
  big <- json_doc(page = 1, width = 600, height = 400)
  expect_equal(big$draw_calls[[1]]$path$outlines[[1]]$r, 100)
  expect_equal(json_doc(page = 1)$draw_calls[[1]]$path$outlines[[1]]$r, 100)
})

test_that("SVG draws paths as path elements with their rule", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.fill(shapes(), rule = "evenodd", gp = grid::gpar(fill = "gold"))
  grid::grid.stroke(grid::circleGrob(), gp = grid::gpar(col = "red"))
  grid::grid.stroke(grid::circleGrob(r = 0.2), gp = grid::gpar(col = "red"))
  ns <- c(d1 = "http://www.w3.org/2000/svg")
  for (as in c("svg", "svgp")) {
    x <- xml2::read_xml(ugd_render(as = as))
    p <- xml2::xml_find_all(x, "//d1:path", ns)
    expect_length(p, 3)
    d <- xml2::xml_attr(p[[1]], "d")
    expect_equal(lengths(regmatches(d, gregexpr("M", d))), 5)
    if (as == "svg") {
      expect_match(xml2::xml_attr(p[[1]], "style"), "fill-rule: evenodd")
      # two strokes of one style share a group
      expect_equal(xml2::xml_name(xml2::xml_parent(p[[2]])), "g")
      expect_match(xml2::xml_attr(xml2::xml_parent(p[[2]]), "style"), "stroke: #FF0000")
    } else {
      expect_equal(xml2::xml_attr(p[[1]], "fill-rule"), "evenodd")
    }
  }
})

test_that("Cairo renderers fill paths with their rule", {
  skip_if_not("png" %in% ugd_renderers()$id)
  skip_if_not_installed("png")
  ugd(width = 200, height = 100, bg = "white")
  on.exit(dev.off())
  grid::grid.newpage()
  sq <- function(w) grid::polygonGrob(0.5 + c(-w, w, w, -w), 0.5 + c(-w, -w, w, w))
  rings <- grid::gTree(children = grid::gList(sq(0.4), sq(0.2)))
  grid::grid.fill(rings, vp = grid::viewport(x = 0.25, width = 0.5),
                  gp = grid::gpar(fill = "black"))
  grid::grid.fillStroke(rings, rule = "evenodd", vp = grid::viewport(x = 0.75, width = 0.5),
                        gp = grid::gpar(fill = "black", col = "red", lwd = 3))
  for (zoom in c(1, 2)) {
    img <- png::readPNG(ugd_render(as = "png", zoom = zoom))
    px <- function(x, y) img[y, x, 1:3]
    expect_equal(px(50, 50), c(0, 0, 0))   # winding: the centre is filled
    expect_equal(px(20, 50), c(0, 0, 0))
    expect_equal(px(150, 50), c(1, 1, 1))  # evenodd: a hole
    expect_equal(px(120, 50), c(0, 0, 0))
    expect_equal(px(130, 50), c(1, 0, 0))  # stroked: the inner square
  }
})

test_that("TikZ draws paths with their rule", {
  ugd(width = 200, height = 100)
  on.exit(dev.off())
  grid::grid.newpage()
  grid::grid.fillStroke(grid::circleGrob(r = 0.2), rule = "evenodd",
                        gp = grid::gpar(fill = "red"))
  tex <- ugd_render(as = "tikz")
  expect_match(tex, "\\draw[even odd rule,fill={rgb,255:red,255; green,0; blue,0},",
               fixed = TRUE)
  expect_match(tex, "(100.00,50.00) circle (20.00);", fixed = TRUE)
})

test_that("a tile recorded while a path is recorded keeps the path's lines", {
  skip_if_not_installed("jsonlite")
  ugd(width = 300, height = 200)
  d <- dev.cur()
  on.exit(dev.off())
  grid::grid.newpage()
  # R's graphics engine ignores patterns and clipping paths while a path is
  # recorded: set them directly, a tile with a clipping path of its own
  registerS3method("drawDetails", "unigd_path_tile", function(x, recording) {
    grid::grid.segments(0.1, 0.2, 0.9, 0.2)
    unigd:::unigd_test_set_pattern_(d, grDevices:::.tilingPattern(function() {
      unigd:::unigd_test_set_clip_path_(d, grDevices:::.clipPath(function() {
        grid::grid.circle()
        grid::grid.segments()
      }, "winding"), NULL)
      grid::grid.rect()
    }, 0, 0, 10, 10, "repeat"))
    grid::grid.segments(0.1, 0.8, 0.9, 0.8)
  }, envir = asNamespace("grid"))
  grid::grid.stroke(grid::grob(cl = "unigd_path_tile"))
  doc <- json_doc()
  expect_equal(outline_types(doc$draw_calls[[1]]), c("polyline", "polyline"))
})
