test_that("internal functions reject devices that are not unigd devices", {
  pdf(NULL)
  on.exit(dev.off())
  expect_error(unigd_state_(dev.cur()), "Not a valid device number")
  expect_error(unigd_render_(dev.cur(), -1, -1, -1, 1, "svg"),
               "Not a valid device number")
})
