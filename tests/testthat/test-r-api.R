test_that("rendering by plot ID prints nothing", {
  ugd()
  on.exit(dev.off())
  plot.new()
  pid <- ugd_id()
  expect_silent(svg <- ugd_render(page = pid))
  tf <- tempfile(fileext = ".svg")
  on.exit(unlink(tf), add = TRUE)
  expect_silent(ugd_save(tf, page = pid))
})

test_that("ugd_save() writes the rendered bytes", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot(1:3, main = "ä")
  tf <- tempfile()
  on.exit(unlink(tf), add = TRUE)
  # png needs cairo (not built with UNIGD_NO_CAIRO)
  formats <- intersect(c("svg", "json", "png"), ugd_renderers()$id)
  for (as in formats) {
    ugd_save(tf, as = as)
    expected <- ugd_render(as = as)
    if (is.character(expected)) {
      expected <- c(charToRaw(enc2utf8(expected)), as.raw(10))
    }
    expect_identical(readBin(tf, "raw", file.size(tf)), expected)
  }
  expect_error(ugd_save(file.path(tf, "missing", "x.svg")), "Cannot open file")

  # non-ASCII path
  dir <- file.path(tempdir(), "unigd-ü日")
  dir.create(dir, showWarnings = FALSE)
  on.exit(unlink(dir, recursive = TRUE), add = TRUE)
  f <- file.path(dir, "ä.svg")
  ugd_save(f)
  expect_true(file.exists(f))
  expect_identical(readLines(f, warn = FALSE)[1], strsplit(ugd_render(), "\n")[[1]][1])
})

test_that("ugd_save() writes to connections", {
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot(1:3)
  tf <- tempfile()
  on.exit(unlink(tf), add = TRUE)

  con <- file(tf, "w")
  ugd_save(con, as = "svg")
  close(con)
  expect_identical(paste(readLines(tf), collapse = "\n"), ugd_render(as = "svg"))

  skip_if_not("png" %in% ugd_renderers()$id, "png needs cairo")
  con <- file(tf, "wb")
  ugd_save(con, as = "png")
  close(con)
  expect_identical(readBin(tf, "raw", file.size(tf)), ugd_render(as = "png"))
})

test_that("device numbers can be plain integers", {
  ugd()
  d <- as.integer(dev.cur())
  on.exit(close_devices(d))
  plot.new()
  text(0.5, 0.5, "plain_int")
  expect_equal(ugd_state(which = d)$hsize, 1)
  expect_match(ugd_render(which = d), "plain_int", fixed = TRUE)
  expect_s3_class(ugd_id(which = d), "unigd_pid")
  ugd_close(which = d)
  expect_false(d %in% dev.list())
})

test_that("unopened and non-unigd devices give clear errors", {
  expect_error(ugd_state(which = 63), "Device 63 is not open")
  expect_error(ugd_render(which = 63), "Device 63 is not open")
  pdf(NULL)
  other <- dev.cur()
  on.exit(close_devices(other))
  expect_error(ugd_state(which = other), "is not of type unigd")
  expect_error(ugd_state(), "is not of type unigd")
})

test_that("ugd_close ignores unopened and non-unigd devices", {
  expect_null(ugd_close(which = 63))
  pdf(NULL)
  other <- dev.cur()
  on.exit(close_devices(other))
  expect_null(ugd_close(which = other))
  expect_true(other %in% dev.list())
})

test_that("inline helpers close only their own device", {
  pdf(NULL)
  outer <- dev.cur()
  on.exit(close_devices(outer))
  before <- dev.list()

  s <- ugd_render_inline({
    plot.new()
    text(0.5, 0.5, "inline_marker")
  })
  expect_match(s, "inline_marker", fixed = TRUE)
  expect_equal(dev.list(), before)
  expect_equal(dev.cur(), outer)

  # Code that opens another device: render and close the unigd device anyway.
  inner <- NULL
  s <- ugd_render_inline({
    plot.new()
    text(0.5, 0.5, "inline_other")
    pdf(NULL)
    inner <- dev.cur()
  })
  expect_match(s, "inline_other", fixed = TRUE)
  expect_true(inner %in% dev.list())
  expect_false("unigd" %in% names(dev.list()))
  dev.off(inner)

  tf <- tempfile(fileext = ".svg")
  on.exit(unlink(tf), add = TRUE)
  ugd_save_inline({
    plot.new()
    text(0.5, 0.5, "inline_save")
  }, file = tf)
  expect_match(paste(readLines(tf), collapse = "\n"), "inline_save", fixed = TRUE)
  expect_equal(dev.list(), before)
  expect_equal(dev.cur(), outer)

  expect_error(ugd_render_inline(stop("boom")), "boom")
  expect_equal(dev.list(), before)
})

test_that("pages are found by index, negative indices count from the newest", {
  ugd()
  on.exit(dev.off())
  for (i in 1:10) {
    plot.new()
    text(0, 0, paste0("plot_", i))
  }
  page_text <- function(page) ugd_render(page = page, as = "strings")
  expect_equal(page_text(4), "plot_4")
  expect_equal(page_text(-4), "plot_6")
  expect_equal(page_text(1), "plot_1")
  expect_equal(page_text(0), "plot_10")
  expect_equal(page_text(10), "plot_10")
  expect_equal(page_text(-9), "plot_1")
  expect_error(page_text(11))
  expect_error(page_text(-10))
})
