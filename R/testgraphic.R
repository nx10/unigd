#' Plot a test pattern for evaluating graphics devices.
#'
#' Renders a 4x4 grid of panels, each isolating one group of features: all
#' drawing primitives (rectangles, circles, lines, polylines, polygons, paths,
#' text, rasters), fill rules, line types, caps and joins, fonts, rotation and
#' alignment, text metrics, characters that need escaping, plotmath and
#' Unicode, clipping, transparency and point characters.
#'
#' Red marks are guides: they show where an anchor point, an endpoint or a
#' clip boundary must be, so deviations are easy to spot by eye.
#'
#' @return Invisible `NULL`; called for the side effect of drawing.
#'
#' @export
#'
#' @examples
#' \dontrun{
#'
#' ugd_test_pattern()
#' }
ugd_test_pattern <- function() {
  old_par <- graphics::par(
    mfrow = c(4, 4),
    mar = c(0.5, 0.5, 1.5, 0.5),
    oma = c(0, 0, 2, 0)
  )
  on.exit(graphics::par(old_par))

  panels <- test_pattern_panels()
  for (title in names(panels)) {
    graphics::plot.new()
    graphics::plot.window(xlim = c(0, 1), ylim = c(0, 1))
    graphics::title(main = title, cex.main = 0.9)
    graphics::box()
    panels[[title]]()
  }

  graphics::mtext("unigd test pattern", outer = TRUE, cex = 1.2, font = 2)
  invisible()
}

# Panels of ugd_test_pattern(), in drawing order. Each draws into the unit
# square of the current plot.
test_pattern_panels <- function() {
  list(
    "Rectangles" = tp_rectangles,
    "Circles" = tp_circles,
    "Polygons" = tp_polygons,
    "Paths & fill rules" = tp_paths,
    "Line types" = tp_line_types,
    "Caps & joins" = tp_caps_joins,
    "Curves & thin lines" = tp_curves,
    "Rasters" = tp_rasters,
    "Fonts & sizes" = tp_fonts,
    "Rotation & alignment" = tp_rotation,
    "Text metrics" = tp_text_metrics,
    "Special characters" = tp_special_chars,
    "Plotmath & Unicode" = tp_math_unicode,
    "Clipping" = tp_clipping,
    "Transparency" = tp_transparency,
    "Points (pch 0-25)" = tp_points
  )
}

tp_label <- function(x, y, label, ...) {
  graphics::text(x, y, label, cex = 0.55, ...)
}

tp_cross <- function(x, y, cex = 1.5) {
  graphics::points(x, y, pch = 3, cex = cex, col = "red")
}

tp_rectangles <- function() {
  graphics::rect(0.05, 0.45, 0.3, 0.75, col = "steelblue", border = NA)
  graphics::rect(0.375, 0.45, 0.625, 0.75, col = NA, border = "darkred", lwd = 2)
  graphics::rect(0.7, 0.45, 0.95, 0.75, col = "gold", border = "black",
                 lty = 2, lwd = 2)
  tp_label(c(0.175, 0.5, 0.825), 0.38, c("fill", "border", "both"))
  swatches <- grDevices::hcl.colors(8)
  x0 <- 0.05 + (seq_along(swatches) - 1) * 0.1125
  graphics::rect(x0, 0.82, x0 + 0.1, 0.95, col = swatches, border = NA)
  graphics::rect(0.05, 0.06, 0.95, 0.28, col = "grey90", border = "grey40",
                 lwd = 6, ljoin = 1)
}

tp_circles <- function() {
  radii <- c(0.18, 0.13, 0.08, 0.04)
  graphics::symbols(
    rep(0.3, 4), rep(0.45, 4), circles = radii, inches = FALSE, add = TRUE,
    fg = c("darkred", "darkorange", "darkgreen", "darkblue"),
    bg = c("coral", "gold", "lightgreen", "cornflowerblue"), lwd = 2
  )
  graphics::symbols(0.75, 0.6, circles = 0.15, inches = FALSE, add = TRUE,
                    fg = "navy", bg = NA, lwd = 4)
  graphics::symbols(seq(0.55, 0.95, length.out = 6), rep(0.15, 6),
                    circles = seq(0.005, 0.03, length.out = 6),
                    inches = FALSE, add = TRUE, fg = NA, bg = "grey30")
}

tp_polygons <- function() {
  graphics::polygon(c(0.08, 0.38, 0.23), c(0.08, 0.08, 0.4),
                    col = "lightblue", border = "blue", lwd = 2)
  graphics::polygon(c(0.5, 0.92, 0.72, 0.92, 0.5), c(0.25, 0.06, 0.24, 0.42, 0.25),
                    col = "aquamarine", border = "darkgreen", lwd = 2)
  # self intersecting star: the default winding rule fills the center
  a <- pi / 2 + (0:4) * 4 * pi / 5
  graphics::polygon(0.3 + 0.2 * cos(a), 0.7 + 0.2 * sin(a),
                    col = "gold", border = "darkorange", lwd = 2)
  graphics::polygon(c(0.62, 0.94, 0.78), c(0.52, 0.52, 0.9),
                    col = NA, border = "purple", lty = 2, lwd = 2)
}

tp_paths <- function() {
  square <- function(cx, cy, r) list(x = cx + c(-r, r, r, -r), y = cy + c(-r, -r, r, r))
  # inner square runs in the same direction as the outer one: only evenodd
  # leaves a hole
  for (i in 1:2) {
    cx <- c(0.25, 0.75)[i]
    rule <- c("winding", "evenodd")[i]
    o <- square(cx, 0.3, 0.2)
    h <- square(cx, 0.3, 0.1)
    graphics::polypath(c(o$x, NA, h$x), c(o$y, NA, h$y), rule = rule,
                       col = "violet", border = "purple")
    tp_label(cx, 0.56, rule)
  }
  t <- seq(0, 2 * pi, length.out = 61)[-61]
  ring <- function(r) list(x = 0.5 + r * cos(t), y = 0.8 + r * 0.55 * sin(t))
  rings <- lapply(c(0.3, 0.2, 0.1), ring)
  graphics::polypath(c(rings[[1]]$x, NA, rings[[2]]$x, NA, rings[[3]]$x),
                     c(rings[[1]]$y, NA, rings[[2]]$y, NA, rings[[3]]$y),
                     col = "steelblue", border = "navy", rule = "evenodd")
}

tp_line_types <- function() {
  lty_names <- c("solid", "dashed", "dotted", "dotdash", "longdash", "twodash")
  for (i in seq_along(lty_names)) {
    y <- 0.95 - i * 0.11
    graphics::segments(0.32, y, 0.95, y, lty = lty_names[i], lwd = 1.5)
    tp_label(0.03, y, lty_names[i], adj = c(0, 0.5))
  }
  # dash lengths scale with the line width
  for (i in 1:2) {
    y <- 0.2 - (i - 1) * 0.12
    graphics::segments(0.32, y, 0.95, y, lty = "dashed", lwd = c(3, 6)[i])
    tp_label(0.03, y, paste("dashed lwd", c(3, 6)[i]), adj = c(0, 0.5))
  }
}

tp_caps_joins <- function() {
  lend_names <- c("round", "butt", "square")
  for (i in 0:2) {
    y <- 0.88 - i * 0.17
    graphics::segments(0.3, y, 0.92, y, lwd = 10, lend = i, col = "steelblue")
    graphics::segments(0.3, y, 0.92, y, lwd = 0.5, col = "red")
    tp_label(0.03, y, lend_names[i + 1], adj = c(0, 0.5))
  }
  ljoin_names <- c("round", "mitre", "bevel")
  for (i in 0:2) {
    x <- 0.15 + i * 0.35
    xs <- c(x - 0.08, x, x + 0.08)
    ys <- c(0.1, 0.32, 0.1)
    graphics::lines(xs, ys, lwd = 8, ljoin = i, col = "steelblue")
    graphics::lines(xs, ys, lwd = 0.5, col = "red")
    tp_label(x, 0.04, ljoin_names[i + 1])
  }
}

tp_curves <- function() {
  t <- seq(0, 2 * pi, length.out = 80)
  graphics::lines(0.05 + 0.9 * t / (2 * pi), 0.82 + 0.1 * sin(t),
                  col = "blue", lwd = 1.5)
  t <- seq(0, 4 * pi, length.out = 150)
  r <- 0.02 + 0.15 * t / (4 * pi)
  graphics::lines(0.25 + r * cos(t), 0.35 + r * sin(t), col = "darkgreen",
                  lwd = 1.5)
  # thin lines fanning out at several angles
  for (angle in seq(0, 90, by = 15) * pi / 180) {
    graphics::segments(0.55, 0.1, 0.55 + 0.4 * cos(angle), 0.1 + 0.5 * sin(angle),
                       lwd = 0.5)
  }
}

tp_rasters <- function() {
  checker <- grDevices::as.raster(
    outer(1:4, 1:4, function(i, j) (i + j) %% 2)
  )
  graphics::rasterImage(checker, 0.05, 0.55, 0.3, 0.92, interpolate = FALSE)
  tp_label(0.175, 0.49, "no interp")
  graphics::rasterImage(checker, 0.375, 0.55, 0.625, 0.92, interpolate = TRUE)
  tp_label(0.5, 0.49, "interp")
  gradient <- grDevices::as.raster(matrix(grDevices::hcl.colors(32), nrow = 1))
  graphics::rasterImage(gradient, 0.05, 0.1, 0.55, 0.35)
  # R rotates rasters about their bottom-left corner (red cross)
  quad <- grDevices::as.raster(matrix(c("red", "green", "blue", "yellow"), nrow = 2))
  graphics::rasterImage(quad, 0.92, 0.55, 1.12, 0.8, angle = 90,
                        interpolate = FALSE)
  tp_cross(0.92, 0.55)
  graphics::rasterImage(quad, 0.65, 0.1, 0.85, 0.3, angle = 30,
                        interpolate = FALSE)
  tp_cross(0.65, 0.1)
}

tp_fonts <- function() {
  faces <- c("plain", "bold", "italic", "bold-italic")
  for (i in 1:4) {
    graphics::text(0.05, 0.95 - (i - 1) * 0.12, faces[i], font = i,
                   cex = 0.8, adj = c(0, 1))
  }
  families <- c("serif", "mono")
  for (i in 1:2) {
    graphics::text(0.6, 0.95 - (i - 1) * 0.12, families[i], family = families[i],
                   cex = 0.8, adj = c(0, 1))
  }
  cex_vals <- c(0.5, 0.7, 0.9, 1.1, 1.3, 1.6)
  x <- 0.05
  for (cx in cex_vals) {
    label <- paste0(cx, "x")
    graphics::text(x, 0.2, label, cex = cx, adj = c(0, 0))
    x <- x + graphics::strwidth(label, cex = cx) + 0.03
  }
}

tp_rotation <- function() {
  tp_cross(0.3, 0.6)
  for (angle in c(-90, -45, 0, 45, 90, 135, 180)) {
    graphics::text(0.3, 0.6, paste0("   ", angle, "\u00B0"), srt = angle,
                   cex = 0.75, adj = c(0, 0.5))
  }
  graphics::abline(v = 0.75, col = "red", lwd = 0.5)
  adj <- c(0, 0.5, 1)
  for (i in seq_along(adj)) {
    graphics::text(0.75, 0.32 - (i - 1) * 0.1, paste0("hadj ", adj[i]),
                   adj = c(adj[i], 0.5), cex = 0.7)
  }
}

tp_text_metrics <- function() {
  strs <- c("Aqg", "WIDE", "ij")
  cexs <- c(1.2, 0.9, 1.5)
  ys <- c(0.75, 0.47, 0.19)
  for (i in seq_along(strs)) {
    w <- graphics::strwidth(strs[i], cex = cexs[i])
    h <- graphics::strheight(strs[i], cex = cexs[i])
    x <- 0.5 - w / 2
    graphics::rect(x, ys[i], x + w, ys[i] + h, border = "red", lty = 2)
    graphics::text(x, ys[i], strs[i], adj = c(0, 0), cex = cexs[i])
  }
}

tp_special_chars <- function() {
  s <- c("'single' \"double\"", "< > & %  $ #", "\\ ~ ^ _ { }",
         "[  two  spaces  ]")
  for (i in seq_along(s)) {
    graphics::text(0.5, 0.88 - (i - 1) * 0.22, s[i], cex = 0.8, family = "mono")
  }
}

tp_math_unicode <- function() {
  graphics::text(0.5, 0.82, expression(bar(x) == sum(frac(x[i], n), i == 1, n)),
                 cex = 0.9)
  graphics::text(0.5, 0.55, expression(integral(f(x) * dx, a, b)), cex = 0.9)
  graphics::text(0.5, 0.32, "\u00E9\u00E8 \u00F8\u00D8 \u00E5\u00C5 \u00E6\u00C6")
  graphics::text(0.5, 0.15, "\u03B1\u03B2\u03B3 \u03B4\u03B5\u03B6 \u03C0\u03A3\u03A9")
}

tp_clipping <- function() {
  graphics::rect(0.2, 0.1, 0.8, 0.7, border = "grey50", lty = 3)
  graphics::clip(0.2, 0.8, 0.1, 0.7)
  graphics::symbols(0.5, 0.4, circles = 0.45, inches = FALSE, add = TRUE,
                    fg = "blue", bg = "lightblue", lwd = 2)
  graphics::segments(0, 0.4, 1, 0.4, col = "darkgreen", lwd = 2)
  # back to the full plot region
  usr <- graphics::par("usr")
  graphics::clip(usr[1], usr[2], usr[3], usr[4])
  graphics::rect(0.2, 0.1, 0.8, 0.7, border = "red", lty = 2, lwd = 1.5)
  tp_label(0.5, 0.85, "clipped to the red box")
}

tp_transparency <- function() {
  # stripes make alpha visible
  graphics::rect(seq(0, 0.9, 0.1), 0, seq(0.05, 0.95, 0.1), 1,
                 col = "grey85", border = NA)
  fills <- grDevices::adjustcolor(c("red", "green", "blue"), alpha.f = 0.4)
  graphics::symbols(c(0.35, 0.5, 0.65), c(0.72, 0.62, 0.72),
                    circles = rep(0.15, 3), inches = FALSE, add = TRUE,
                    fg = NA, bg = fills)
  # alpha on the stroke only
  graphics::segments(0.05, 0.4, 0.95, 0.4, lwd = 8,
                     col = grDevices::adjustcolor("black", 0.5))
  alpha <- seq(0.1, 1, length.out = 20)
  x0 <- 0.05 + (seq_along(alpha) - 1) * 0.045
  rgb <- grDevices::col2rgb("steelblue") / 255
  graphics::rect(x0, 0.08, x0 + 0.045, 0.28, border = NA,
                 col = grDevices::rgb(rgb[1], rgb[2], rgb[3], alpha))
}

tp_points <- function() {
  k <- 0:25
  x <- 0.08 + (k %% 7) * (0.84 / 6)
  y <- 0.82 - (k %/% 7) * 0.25
  graphics::points(x, y, pch = k, bg = "gold", cex = 1.5)
  tp_label(x, y - 0.1, k)
}
