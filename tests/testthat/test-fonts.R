# Font matching, aliases and metrics.

skip_if_not_installed("xml2")
# Font lookup depends on the fonts installed on the machine; CRAN's Windows
# machines vary.
if (.Platform$OS.type == "windows") skip_on_cran()

test_that("font sets weight/style", {
  x <- xmlSVG({
    plot.new()
    text(0.5, seq(0.9, 0.1, length = 4), "a", font = 1:4)
  })
  text <- xml2::xml_find_all(x, ".//d1:text")
  expect_equal(style_attr(text, "font-weight"), c(NA, "bold", NA, "bold"))
  expect_equal(style_attr(text, "font-style"), c(NA, NA, "italic", "italic"))
})

test_that("metrics are computed for different weight/style", {
  skip_if_not_installed("fontquiver")
  x <- xmlSVG(user_fonts = fontquiver::font_families("Bitstream Vera"), {
    plot.new()
    text(1, 1, "text")
    text(1, 1, "text", font = 2)
    text(1, 1, "text", font = 4)
  })
  text <- xml2::xml_find_all(x, ".//d1:text")
  x <- xml2::xml_attr(text, "textLength")
  expect_false(any(x[2:3] == x[1]))
})

test_that("symbol font family is the font matched for symbol", {
  matched_symbol_font <- match_family("symbol")

  x <- xmlSVG({
    plot(c(0,2), c(0,2), type = "n", axes = FALSE, xlab = "", ylab = "")
    text(1, 1, expression(symbol("\042")))
  })
  text <- xml2::xml_find_all(x, ".//d1:text")
  expect_equal(first_family(text), matched_symbol_font)
})

test_that("throw on malformed alias", {
  expect_error(validate_aliases(list(mono = letters), list()), "must be scalar")
  expect_warning(validate_aliases(list(sans = "foobar"), list()), "not found")
})

test_that("fonts are aliased", {
  skip_if_not_installed("fontquiver")
  matched <- match_family("cursive")
  x <- xmlSVG(
    system_fonts = list(sans = matched),
    user_fonts = list(mono = fontquiver::font_faces("Bitstream Vera", "Mono")),
    {
      plot.new()
      text(0.5, 0.1, "a", family = "serif")
      text(0.5, 0.5, "a", family = "sans")
      text(0.5, 0.9, "a", family = "mono")
    })
  text <- xml2::xml_find_all(x, ".//d1:text")
  families <- first_family(text)

  expect_false(families[[1]] == "serif")
  expect_true(all(families[2:3] == c(matched, "Bitstream Vera Sans Mono")))
})

test_that("metrics are computed for different fonts", {
  skip_if_not_installed("fontquiver")
  aliases <- fontquiver::font_families("Bitstream Vera")
  x <- xmlSVG(user_fonts = aliases, {
    plot.new()
    text(0.5, 0.9, "a", family = "serif")
    text(0.5, 0.9, "a", family = "mono")
  })
  text <- xml2::xml_find_all(x, ".//d1:text")
  x_attr <- xml2::xml_attr(text, "textLength")
  y_attr <- xml2::xml_attr(text, "y")

  expect_false(x_attr[[1]] == x_attr[[2]])
  expect_false(y_attr[[1]] == y_attr[[2]])
})

test_that("unicode characters in plotmath are handled", {
  rho <- suppressWarnings(as.name("\u03c1"))
  expr <- call("*", rho, rho)

  x <- xmlSVG({
    plot.new()
    text(0.5, 0.5, as.expression(expr))
  })
  text <- xml2::xml_find_all(x, ".//d1:text")
  x_attr <- as.double(xml2::xml_attr(text, "x"))

  expect_true(x_attr[2] - x_attr[1] > 0)
})

test_that("font family is the font the metrics come from, with a generic fallback", {
  x <- xmlSVG({
    plot.new()
    text(0.5, 0.1, "a", family = "sans")
    text(0.5, 0.5, "a", family = "serif")
    text(0.5, 0.9, "a", family = "mono")
  })
  text <- xml2::xml_find_all(x, ".//d1:text")
  expected <- vapply(c("sans", "serif", "mono"), match_family, "")
  expect_equal(first_family(text), unname(expected))
  expect_equal(sub("^.*, ", "", style_attr(text, "font-family")),
               c("sans-serif", "serif", "monospace"))
})

test_that("strwidth has fallback for unknown glyphs", {
  skip_if_not_installed("fontquiver")
  xmlSVG(user_fonts = fontquiver::font_families("Bitstream Vera"), {
    plot.new()
    w <- strwidth("正規分布")
  })
  expect_true(w > 0)
})

test_that("string widths are cached by font, face, size and string", {
  w <- function(s = "Wide text", cex = 1, font = 1, family = "sans") {
    strwidth(s, units = "inches", cex = cex, font = font, family = family)
  }
  variants <- list(list(), list(cex = 1.5), list(font = 2), list(family = "mono"),
                   list(s = "Wide texts"))
  # Each measured alone, on a device with an empty cache.
  fresh <- vapply(variants, function(v) {
    ugd(width = 300, height = 200)
    on.exit(dev.off())
    plot.new()
    do.call(w, v)
  }, 0)
  # One device: each right after the others are cached.
  ugd(width = 300, height = 200)
  on.exit(dev.off())
  plot.new()
  cached <- vapply(c(variants, variants), function(v) do.call(w, v), 0)
  expect_identical(cached, c(fresh, fresh))
  expect_equal(fresh[[2]] / fresh[[1]], 1.5, tolerance = 1e-2)
})
