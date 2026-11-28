test_that("re-rendering does not replay into or resize the current device", {
  ugd(width = 400, height = 300)
  d <- dev.cur()
  plot(1:10)
  text(5, 5, "c1_marker")

  tf <- tempfile(fileext = ".pdf")
  pdf(tf, width = 3, height = 2)
  other <- dev.cur()
  on.exit(close_devices(c(d, other)))

  svg <- ugd_render(width = 800, height = 600, which = d)

  expect_equal(dev.cur(), other)
  expect_equal(dev.size("in"), c(3, 2))
  expect_false(ugd_state(d)$active)
  expect_match(svg, "c1_marker", fixed = TRUE)
  expect_match(svg, 'width="800.00"', fixed = TRUE)

  dev.off(other)
  expect_equal(count_pdf_pages(tf), 0)
})

test_that("removing a plot does not replay into the current device", {
  ugd(width = 400, height = 300)
  d <- dev.cur()
  plot.new()
  text(0.5, 0.5, "first_plot")
  plot.new()
  text(0.5, 0.5, "second_plot")

  tf <- tempfile(fileext = ".pdf")
  pdf(tf, width = 3, height = 2)
  other <- dev.cur()
  on.exit(close_devices(c(d, other)))

  expect_true(ugd_remove(which = d))
  expect_equal(dev.cur(), other)
  expect_equal(dev.size("in"), c(3, 2))
  expect_equal(ugd_state(d)$hsize, 1)
  expect_match(ugd_render(which = d), "first_plot", fixed = TRUE)

  dev.off(other)
  expect_equal(count_pdf_pages(tf), 0)
})

test_that("reset_par is captured from and applied to the unigd device", {
  pdf(NULL)
  other <- dev.cur()
  par(mar = c(0, 0, 0, 0))
  ugd(reset_par = TRUE)
  d <- dev.cur()
  on.exit(close_devices(c(other, d)))
  default_mar <- par("mar")
  expect_false(isTRUE(all.equal(default_mar, c(0, 0, 0, 0))))

  par(mar = c(1, 1, 1, 1))
  plot.new()
  dev.set(other)
  ugd_clear(which = d)
  expect_equal(dev.cur(), other)
  expect_equal(par("mar"), c(0, 0, 0, 0))
  dev.set(d)
  expect_equal(par("mar"), default_mar)
})

test_that("reset_par does not open another device", {
  skip_if(!is.null(dev.list()), "other devices are open")
  ugd(reset_par = TRUE)
  on.exit(dev.off())
  expect_equal(names(dev.list()), "unigd")
})

test_that("removing an invalid page index changes nothing", {
  ugd()
  on.exit(dev.off())
  plot.new()
  text(0.5, 0.5, "page_one")
  plot.new()
  text(0.5, 0.5, "page_two")

  expect_false(ugd_remove(page = 5))
  expect_false(ugd_remove(page = -5))
  expect_equal(ugd_state()$hsize, 2)

  text(0.5, 0.2, "still_drawing")
  svg <- ugd_render(page = 2)
  expect_match(svg, "page_two", fixed = TRUE)
  expect_match(svg, "still_drawing", fixed = TRUE)
  expect_match(ugd_render(page = 1, width = 300, height = 200), "page_one",
               fixed = TRUE)
})

test_that("removing an earlier page keeps drawing on the current page", {
  ugd()
  on.exit(dev.off())
  for (i in 1:3) {
    plot.new()
    text(0.5, 0.5, paste0("label_", i))
  }
  expect_true(ugd_remove(page = 1))
  expect_equal(ugd_state()$hsize, 2)

  text(0.5, 0.2, "after_remove")
  svg <- ugd_render(page = 0)
  expect_match(svg, "label_3", fixed = TRUE)
  expect_match(svg, "after_remove", fixed = TRUE)

  # Re-render both remaining pages through the history (new size).
  p1 <- ugd_render(page = 1, width = 300, height = 200)
  expect_match(p1, "label_2", fixed = TRUE)
  expect_no_match(p1, "label_1", fixed = TRUE)
  expect_no_match(p1, "label_3", fixed = TRUE)
  p2 <- ugd_render(page = 2, width = 310, height = 210)
  expect_match(p2, "label_3", fixed = TRUE)
  expect_match(p2, "after_remove", fixed = TRUE)

  text(0.5, 0.8, "after_rerender")
  expect_match(ugd_render(page = 0), "after_rerender", fixed = TRUE)
})

test_that("removing the only page leaves the device usable", {
  ugd()
  on.exit(dev.off())
  plot.new()
  text(0.5, 0.5, "only_page")
  expect_true(ugd_remove())
  expect_equal(ugd_state()$hsize, 0)
  expect_false(ugd_remove())

  plot.new()
  text(0.5, 0.5, "new_page")
  expect_equal(ugd_state()$hsize, 1)
  expect_match(ugd_render(), "new_page", fixed = TRUE)
})

test_that("removing a page by a stale plot ID fails", {
  ugd()
  on.exit(dev.off())
  plot.new()
  plot.new()
  first <- ugd_id(1)
  expect_true(ugd_remove(page = first))
  expect_error(ugd_remove(page = first), "Not a valid plot ID")
  expect_error(ugd_render(page = first), "Not a valid plot ID")
  expect_equal(ugd_state()$hsize, 1)
})

test_that("a re-render requested while grid draws is served without a replay", {
  # httpgd issue 184: a replay in the middle of grid.draw() reset grid's
  # viewport tree, and the running code then failed in upViewport()/depth().
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  grid::grid.rect()
  st <- new.env()
  st$armed <- TRUE
  served <- grDevices::recordGraphics(
    if (st$armed) {
      st$armed <- FALSE
      grid::pushViewport(grid::viewport(name = "probe"))
      unigd_test_call_start_(d, "render", 333, 222)
      done <- unigd_test_call_poll_(2000)
      grid::upViewport()
      done
    },
    list(st = st, d = d),
    getNamespace("unigd")
  )
  res <- unigd_test_call_finish_()
  expect_true(served)
  expect_true(res$finished)
  expect_true(res$ok)
  expect_match(ugd_render(width = 333, height = 222), 'width="333.00"', fixed = TRUE)
})

test_that("C API calls that arrive during a replay are deferred, not nested", {
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "replay_probe")
  st <- new.env()
  st$armed <- FALSE
  st$done <- NA
  grDevices::recordGraphics(
    if (st$armed) {
      st$armed <- FALSE
      unigd_test_call_start_(d, "remove", 0, 0)
      st$done <- unigd_test_call_poll_(200)
    },
    list(st = st, d = d),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  svg <- ugd_render(width = 300, height = 200) # replays the display list
  expect_false(st$done)
  expect_match(svg, "replay_probe", fixed = TRUE)

  # The deferred remove runs once the replay is over.
  res <- unigd_test_call_finish_()
  expect_true(res$finished)
  expect_true(res$ok)
  expect_equal(ugd_state()$hsize, 0)
})
