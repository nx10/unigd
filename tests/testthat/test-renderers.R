render_as <- function(as, code, ...) {
  ugd_render_inline(code, as = as, width = 300, height = 200, ...)
}


test_that("Cairo renderers fail cleanly on invalid sizes", {
  skip_if_not("png" %in% ugd_renderers()$id)
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  expect_error(ugd_render(as = "png", width = 40000, height = 100), "Rendering failed")
  if ("tiff" %in% ugd_renderers()$id) {
    expect_error(ugd_render(as = "tiff", width = 40000, height = 100), "Rendering failed")
  }
  expect_gt(length(ugd_render(as = "png", width = 300, height = 200)), 0)
})
