test_that("internal functions reject devices that are not unigd devices", {
  pdf(NULL)
  on.exit(dev.off())
  expect_error(unigd_state_(dev.cur()), "Not a valid device number")
  expect_error(unigd_render_(dev.cur(), -1, -1, -1, 1, "svg"),
               "Not a valid device number")
})

test_that("closing the device releases a pending C API call", {
  skip_on_wasm("calls the C API from another thread")
  tf <- tempfile(fileext = ".pdf")
  pdf(tf)
  other <- dev.cur()
  on.exit(close_devices(other))
  ugd()
  d <- dev.cur()
  plot(1:10)

  res <- unigd_test_close_while_pending_(d)
  expect_true(res$finished)
  expect_false(res$rendered)
  expect_lt(res$seconds, slow(2))
  expect_false(res$after_render)
  expect_false(res$after_remove)
  expect_false(res$after_clear)
  expect_false(d %in% dev.list())

  # The abandoned task runs now and must not touch any device.
  pump_events()
  expect_equal(dev.cur(), other)
  expect_equal(dev.size("in"), c(7, 7))
  dev.off(other)
  expect_equal(count_pdf_pages(tf), 0)
})
