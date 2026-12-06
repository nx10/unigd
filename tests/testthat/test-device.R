test_that("the device reports the graphics engine features it supports", {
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
  # R >= 4.6
  if (getRversion() >= "4.6.0") expect_true(cap$variableFonts)
})
