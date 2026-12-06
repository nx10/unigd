# Visual regression cases.
#
# Each case is one small, deterministic plot that isolates one feature. Cases
# are drawn on a fresh device, so they may set par() freely.
#
# Fields:
#   name     unique id, used for file names and baselines
#   group    report section
#   draw     function() that draws one or more pages
#   width, height  device size in points (1/72 in)
#   bg       device background
#   expect   "supported" or "unsupported" (engine features unigd lacks today;
#            reported, never counted as failures)
#   known    named list renderer -> known bug this case exposes; keys are
#            renderer ids, report column ids, or the families "cairo" and
#            "svg*"
#   strings  expected strings for the strings and JSON renderers (any
#            order); a list gives one vector per page

vcase <- function(name, group, draw, width = 300, height = 225, bg = "white",
                  expect = "supported", known = list(), strings = NULL,
                  desc = "") {
  list(
    name = name, group = group, draw = draw, width = width, height = height,
    bg = bg, expect = expect, known = known, strings = strings, desc = desc
  )
}

# Unit square plot region without margins.
canvas <- function(xlim = c(0, 1), ylim = c(0, 1), mar = c(0, 0, 0, 0)) {
  par(mar = mar)
  plot.new()
  plot.window(xlim = xlim, ylim = ylim, xaxs = "i", yaxs = "i")
}

# Horizontal guide for reading positions.
guide <- function(y, ...) abline(h = y, col = "grey80", lwd = 0.5, ...)

# Busy backdrop so alpha is visible.
stripes <- function() {
  for (i in 0:9) {
    rect(i / 10, 0, (i + 0.5) / 10, 1, col = "grey85", border = NA)
  }
}

checker <- function(n = 4) {
  as.raster(outer(seq_len(n), seq_len(n), function(i, j) (i + j) %% 2))
}

quad_raster <- function() {
  as.raster(matrix(c("red", "blue", "green", "gold"), nrow = 2))
}

has_textshaping <- function() requireNamespace("textshaping", quietly = TRUE)

`%||%` <- function(a, b) if (is.null(a)) b else a

# A variable font with a weight axis (Inter on Linux, Bahnschrift on
# Windows), or NULL.
variable_font <- function() {
  f <- systemfonts::system_fonts()
  f <- f[f$variable, ]
  hit <- f$path[tolower(basename(f$path)) %in% c("intervariable.ttf", "bahnschrift.ttf")]
  if (length(hit)) hit[1] else NULL
}

# `txt` in a variable font with the weight axis at `wght`, its left baseline
# end at (x, y) bigpts (y up), rotated by `rot` degrees about it. With
# native = FALSE the glyphs are drawn as the outlines systemfonts gives for
# the axes.
draw_weight_run <- function(file, txt, wght, size, x, y, rot, col, native) {
  chars <- strsplit(txt, "")[[1]]
  var <- systemfonts::font_variation(weight = wght)
  gi <- systemfonts::glyph_info(chars, path = file, index = 0L, size = size, variation = var)
  adv <- cumsum(c(0, utils::head(gi$x_advance, -1)))
  a <- rot / 180 * pi
  gx <- x + adv * cos(a)
  gy <- y + adv * sin(a)
  if (native) {
    font <- grDevices::glyphFont(file, 0L, "Variable", 400, "normal",
                                 variations = grDevices::glyphFontVariation(wght = wght))
    info <- grDevices::glyphInfo(
      gi$index, gx, gy, 1L, size, grDevices::glyphFontList(font),
      grDevices::glyphWidth(1), grDevices::glyphHeight(1),
      grDevices::glyphAnchor(0, "left"), grDevices::glyphAnchor(0, "bottom"),
      col = col, rot = rot)
    grid::grid.glyph(info, x = grid::unit(0, "bigpts"), y = grid::unit(0, "bigpts"),
                     hjust = "left", vjust = "bottom")
    return(invisible())
  }
  for (k in seq_along(gi$index)) {
    o <- systemfonts::glyph_outline(gi$index[k], file, 0L, size = size, tolerance = 0.05,
                                    variation = var)
    if (!nrow(o)) next
    grid::grid.path(gx[k] + o$x * cos(a) - o$y * sin(a), gy[k] + o$x * sin(a) + o$y * cos(a),
                    id = o$contour, rule = "winding", default.units = "bigpts",
                    gp = grid::gpar(fill = col, col = NA))
  }
}

# A glyph run of `txt` shaped by textshaping, rotated by `rot` degrees about
# its left end (the glyphs and the baseline), anchored at its centre.
shaped_glyphs <- function(txt, size, family = "sans", col = NA, rot = 0, ...) {
  sh <- textshaping::shape_text(txt, size = size, family = family, ...)$shape
  key <- paste(sh$font_path, sh$font_index)
  fonts <- unique(key)
  font_list <- do.call(grDevices::glyphFontList, lapply(fonts, function(f) {
    r <- sh[match(f, key), ]
    grDevices::glyphFont(r$font_path, r$font_index, family, 400, "normal")
  }))
  a <- rot / 180 * pi
  x <- sh$x_offset * cos(a) - sh$y_offset * sin(a)
  y <- sh$x_offset * sin(a) + sh$y_offset * cos(a)
  w <- max(sh$cell_x1)
  grDevices::glyphInfo(
    sh$index, x, y, match(key, fonts), sh$font_size, font_list,
    grDevices::glyphWidth(w), grDevices::glyphHeight(size),
    hAnchor = grDevices::glyphAnchor(c(0, w / 2 * cos(a)), c("left", "centre")),
    vAnchor = grDevices::glyphAnchor(c(0, w / 2 * sin(a)), c("bottom", "centre")),
    col = col, rot = rot
  )
}

extends <- c("pad", "repeat", "reflect", "none")

# Four bands, one per extend mode, each filled by fill(extend).
extend_bands <- function(fill) {
  grid::grid.newpage()
  for (i in seq_along(extends)) {
    grid::grid.rect(y = 1 - (i - 0.5) / 4, height = 0.22, gp = grid::gpar(
      fill = fill(extends[i]), col = "grey40"))
    grid::grid.text(extends[i], x = 0.01, y = 1 - (i - 0.5) / 4, just = "left",
                    gp = grid::gpar(fontsize = 9))
  }
}

# An asymmetric tile of `size` bigpts, so reflections show: a filled corner,
# a dot and a bar. Tile sizes are whole pixels at scale 2, as ragg rounds them.
tile_grob <- function(size) {
  grid::gTree(children = grid::gList(
    grid::rectGrob(0, 1, 0.4, 0.4, just = c(0, 1), gp = grid::gpar(fill = "steelblue", col = NA)),
    grid::circleGrob(0.65, 0.35, r = 0.2, gp = grid::gpar(fill = "gold", col = "black")),
    grid::segmentsGrob(0.1, 0.1, 0.9, 0.1, gp = grid::gpar(lwd = 2, col = "darkred"))),
    vp = grid::viewport(width = grid::unit(size, "bigpts"), height = grid::unit(size, "bigpts")))
}

# One cell per compositing operator: a translucent circle (the source) on a
# square (the destination), over a grey backdrop.
group_grid <- function(ops, ncol) {
  grid::grid.newpage()
  grid::grid.rect(gp = grid::gpar(fill = "grey85", col = NA))
  nrow <- ceiling(length(ops) / ncol)
  for (i in seq_along(ops)) {
    r <- (i - 1) %/% ncol
    k <- (i - 1) %% ncol
    grid::pushViewport(grid::viewport((k + 0.5) / ncol, 1 - (r + 0.5) / nrow, 1 / ncol,
                                      1 / nrow))
    grid::grid.group(
      grid::circleGrob(0.6, 0.45, r = 0.25, gp = grid::gpar(fill = "#E0302080", col = NA)),
      ops[i],
      grid::rectGrob(0.4, 0.6, 0.45, 0.45, gp = grid::gpar(fill = "#2040C0", col = NA)))
    grid::grid.text(ops[i], y = 0.08, gp = grid::gpar(fontsize = 7))
    grid::popViewport()
  }
}

visual_cases <- list(

  # ---- Lines -----------------------------------------------------------

  vcase("lines_lty", "lines", function() {
    canvas()
    ltys <- c("solid", "dashed", "dotted", "dotdash", "longdash", "twodash",
              "1342", "F4")
    for (i in seq_along(ltys)) {
      y <- 1 - i / (length(ltys) + 1)
      segments(0.05, y, 0.95, y, lty = ltys[i], lwd = 1.5)
    }
  }, desc = "All named line types plus two custom hex patterns."),

  vcase("lines_lty_lwd", "lines", function() {
    canvas()
    lwds <- c(1, 2, 4, 8)
    for (i in seq_along(lwds)) {
      y <- 1 - i / (length(lwds) + 1)
      segments(0.05, y + 0.06, 0.95, y + 0.06, lty = "dashed", lwd = lwds[i])
      segments(0.05, y - 0.06, 0.95, y - 0.06, lty = "dotdash", lwd = lwds[i])
    }
  }, desc = "Dash patterns must scale with line width."),

  vcase("lines_lwd", "lines", function() {
    canvas()
    lwds <- c(0.25, 0.5, 1, 2, 4, 8, 16)
    for (i in seq_along(lwds)) {
      x <- i / (length(lwds) + 1)
      segments(x, 0.1, x, 0.9, lwd = lwds[i], lend = "butt")
    }
  }, desc = "Line widths from hairline to very thick."),

  vcase("lines_lend", "lines", function() {
    canvas()
    ends <- c("round", "butt", "square")
    for (i in seq_along(ends)) {
      y <- 1 - i / 4
      segments(0.2, y, 0.8, y, lwd = 18, lend = ends[i], col = "steelblue")
      segments(0.2, y, 0.8, y, lwd = 1, col = "red")
    }
    abline(v = c(0.2, 0.8), col = "grey50", lwd = 0.5)
  }, desc = "Line end caps; the red center line marks the true endpoints."),

  vcase("lines_ljoin", "lines", function() {
    canvas()
    joins <- c("round", "mitre", "bevel")
    for (i in seq_along(joins)) {
      x <- (i - 0.5) / 3
      lines(x + c(-0.12, 0, 0.12), c(0.2, 0.8, 0.2), lwd = 16,
            ljoin = joins[i], lend = "butt", col = "steelblue")
      lines(x + c(-0.12, 0, 0.12), c(0.2, 0.8, 0.2), lwd = 1, col = "red")
    }
  }, desc = "Line joins at a sharp angle."),

  vcase("lines_lmitre", "lines", function() {
    canvas()
    # right angles have a miter ratio of sqrt(2) ~ 1.41, below both limits
    mitres <- c(1.9, 10)
    for (i in seq_along(mitres)) {
      x <- (i - 0.5) / 2
      lines(x + c(-0.1, -0.1, 0.2), c(0.1, 0.7, 0.7), lwd = 50,
            ljoin = "mitre", lmitre = mitres[i], lend = "butt",
            col = "steelblue")
    }
  }, width = 200, height = 150,
  desc = "Mitre limits 1.9 and 10 on a right angle (ratio 1.41): both corners stay mitred. (ragg clips mitres over the limit where Cairo and SVG bevel, so limits below 1.41 are avoided here.)"),

  vcase("polyline", "lines", function() {
    canvas()
    t <- seq(0, 2 * pi, length.out = 100)
    lines(0.05 + 0.9 * t / (2 * pi), 0.8 + 0.12 * sin(t), col = "blue", lwd = 2)
    zx <- seq(0.05, 0.95, length.out = 21)
    lines(zx, ifelse(seq_along(zx) %% 2 == 0, 0.6, 0.45), col = "darkred",
          lwd = 2)
    t <- seq(0, 6 * pi, length.out = 300)
    r <- 0.01 + 0.18 * t / (6 * pi)
    lines(0.3 + r * cos(t), 0.2 + r * sin(t), col = "darkgreen", lwd = 1.5)
    # NA splits the line into two pieces
    lines(c(0.6, 0.7, NA, 0.8, 0.95), c(0.05, 0.35, NA, 0.05, 0.35), lwd = 3)
  }, desc = "Polylines: sine, zigzag, spiral and an NA break."),

  # ---- Shapes ----------------------------------------------------------

  vcase("rect_fill_border", "shapes", function() {
    canvas()
    rect(0.05, 0.55, 0.3, 0.95, col = "steelblue", border = NA)
    rect(0.375, 0.55, 0.625, 0.95, col = NA, border = "darkred", lwd = 3)
    rect(0.7, 0.55, 0.95, 0.95, col = "gold", border = "black", lwd = 2)
    rect(0.05, 0.05, 0.3, 0.45, col = "lightgreen", border = "darkgreen",
         lwd = 4, ljoin = "mitre")
    rect(0.375, 0.05, 0.625, 0.45, col = "orchid", border = "purple", lwd = 8,
         ljoin = "round")
    # reversed corners
    rect(0.95, 0.45, 0.7, 0.05, col = "coral", border = NA)
  }, desc = "Rects with fill only, border only, both, mitred and round thick borders, reversed corners."),

  vcase("circles", "shapes", function() {
    canvas()
    symbols(c(0.2, 0.5, 0.8), c(0.65, 0.65, 0.65), circles = c(0.15, 0.1, 0.05),
            inches = FALSE, add = TRUE, fg = c("darkred", "navy", "black"),
            bg = c("coral", NA, "gold"), lwd = c(1, 4, 2))
    for (i in 1:8) {
      symbols(i / 9, 0.2, circles = 0.004 * i, inches = FALSE, add = TRUE,
              bg = "grey40", fg = NA)
    }
  }, desc = "Filled and stroked circles down to sub-pixel radii."),

  vcase("polygon", "shapes", function() {
    canvas()
    polygon(c(0.05, 0.3, 0.175), c(0.55, 0.55, 0.95), col = "lightblue",
            border = "blue", lwd = 2)
    polygon(c(0.4, 0.6, 0.5, 0.6, 0.4), c(0.95, 0.95, 0.75, 0.55, 0.55),
            col = "aquamarine", border = "darkgreen", lwd = 2)
    polygon(c(0.7, 0.95, 0.825), c(0.55, 0.55, 0.95), col = NA,
            border = "purple", lty = "dashed", lwd = 2)
    # self intersecting star: default winding fill keeps the center
    a <- pi / 2 + (0:4) * 4 * pi / 5
    polygon(0.25 + 0.2 * cos(a), 0.25 + 0.2 * sin(a) * 1.2, col = "gold",
            border = "darkorange")
    polygon(0.75 + 0.2 * cos(a), 0.25 + 0.2 * sin(a) * 1.2, col = "gold",
            border = "darkorange", fillOddEven = TRUE)
  }, desc = "Convex, concave and open polygons; star with winding (left) and fillOddEven (right)."),

  vcase("path_fill_rule", "shapes", function() {
    canvas()
    sq <- function(cx, cy, r, rev = FALSE) {
      x <- cx + c(-r, r, r, -r)
      y <- cy + c(-r, -r, r, r)
      if (rev) list(x = rev(x), y = rev(y)) else list(x = x, y = y)
    }
    path2 <- function(cx, rule, rev_inner) {
      o <- sq(cx, 0.55, 0.2)
      i <- sq(cx, 0.55, 0.1, rev_inner)
      polypath(c(o$x, NA, i$x), c(o$y, NA, i$y), col = "violet",
               border = "purple", rule = rule, lwd = 2)
    }
    # same direction: winding fills the hole, evenodd keeps it
    path2(0.18, "winding", FALSE)
    path2(0.5, "evenodd", FALSE)
    # opposite direction: hole under both rules
    path2(0.82, "winding", TRUE)
    text(c(0.18, 0.5, 0.82), 0.15, c("winding", "evenodd", "winding rev"),
         cex = 0.8)
  }, strings = c("winding", "evenodd", "winding rev"),
  desc = "Paths with holes: only the middle shape (evenodd, same direction) and the right one show a hole."),

  vcase("path_rings", "shapes", function() {
    canvas()
    t <- seq(0, 2 * pi, length.out = 61)[-61]
    ring <- function(r) list(x = 0.5 + r * cos(t), y = 0.5 + r * 1.33 * sin(t))
    r <- lapply(c(0.35, 0.25, 0.15, 0.05), ring)
    xs <- unlist(lapply(r, function(p) c(p$x, NA)))
    ys <- unlist(lapply(r, function(p) c(p$y, NA)))
    polypath(xs[-length(xs)], ys[-length(ys)], col = "steelblue",
             border = "navy", rule = "evenodd")
  }, desc = "Four concentric rings with evenodd: alternating filled bands."),

  # ---- Points ----------------------------------------------------------

  vcase("pch_all", "points", function() {
    canvas()
    k <- 0:25
    x <- (k %% 7 + 0.5) / 7
    y <- 1 - (k %/% 7 + 0.5) / 4
    points(x, y, pch = k, cex = 2.2, col = "navy", bg = "gold", lwd = 1.5)
  }, desc = "pch 0 to 25 with col and bg."),

  vcase("pch_chars_sizes", "points", function() {
    canvas()
    points((1:6) / 7, rep(0.75, 6), pch = 21, cex = c(0.5, 1, 1.5, 2, 3, 4),
           bg = "coral")
    points((1:6) / 7, rep(0.3, 6), pch = c("A", "z", "%", "+", "#", "."),
           cex = 2)
  }, desc = "Point sizes and character pch."),

  vcase("pch_dense", "points", function() {
    set.seed(2)
    n <- 1500
    x <- rnorm(n)
    y <- rnorm(n)
    par(mfrow = c(2, 2), mar = c(1, 1, 1, 1))
    plot(x, y, axes = FALSE, ann = FALSE)
    plot(x, y, pch = 21, bg = "gold", cex = runif(n, 0.5, 2), axes = FALSE, ann = FALSE)
    plot(x, y, pch = 19, col = adjustcolor(hcl.colors(n), 0.4), axes = FALSE, ann = FALSE)
    plot(x, y, pch = 22, bg = "steelblue", lty = "dashed", axes = FALSE, ann = FALSE)
  }, desc = "Dense scatter plots: open, filled with border and varying size, translucent per-point colours, squares."),

  # ---- Alpha and background --------------------------------------------

  vcase("alpha_stroke", "alpha", function() {
    canvas()
    stripes()
    for (i in 1:4) {
      a <- i / 5
      segments(0.05, 1 - i / 5, 0.95, 1 - i / 5, lwd = 10,
               col = adjustcolor("red", alpha.f = a))
    }
    rect(0.1, 0.05, 0.9, 0.95, border = adjustcolor("blue", 0.4), lwd = 12,
         col = NA)
  }, desc = "Semi-transparent strokes over stripes."),

  vcase("alpha_fill", "alpha", function() {
    canvas()
    stripes()
    cols <- adjustcolor(c("red", "green3", "blue"), alpha.f = 0.4)
    symbols(c(0.4, 0.6, 0.5), c(0.6, 0.6, 0.4), circles = rep(0.22, 3),
            inches = FALSE, add = TRUE, bg = cols, fg = NA)
    # opaque border around a transparent fill
    rect(0.05, 0.05, 0.3, 0.3, col = adjustcolor("orange", 0.5),
         border = "black", lwd = 3)
  }, desc = "Overlapping semi-transparent fills; fill alpha must not affect the border."),

  vcase("alpha_text", "alpha", function() {
    canvas()
    stripes()
    text(0.5, 0.7, "opaque", cex = 2.5)
    text(0.5, 0.3, "half alpha", cex = 2.5, col = adjustcolor("black", 0.5))
  }, strings = c("opaque", "half alpha"),
  desc = "Opaque and semi-transparent text."),

  vcase("bg_transparent", "alpha", function() {
    canvas()
    rect(0.1, 0.1, 0.6, 0.6, col = "steelblue", border = NA)
    rect(0.4, 0.4, 0.9, 0.9, col = adjustcolor("red", 0.5), border = NA)
  }, bg = "transparent",
  desc = "Fully transparent device background."),

  vcase("bg_semi", "alpha", function() {
    canvas()
    rect(0.1, 0.1, 0.6, 0.6, col = "steelblue", border = NA)
    rect(0.4, 0.4, 0.9, 0.9, col = adjustcolor("red", 0.5), border = NA)
  }, bg = "#FF800060",
  desc = "Semi-transparent orange device background."),

  # ---- Text ------------------------------------------------------------

  vcase("text_rotation", "text", function() {
    canvas()
    angles <- c(-90, -45, -30, 0, 30, 45, 90, 180)
    for (i in seq_along(angles)) {
      x <- (i - 0.5) / length(angles)
      points(x, 0.5, pch = 3, col = "red")
      text(x, 0.5, paste0("rot", angles[i]), srt = angles[i], adj = c(0, 0),
           cex = 1.3)
    }
  }, strings = paste0("rot", c(-90, -45, -30, 0, 30, 45, 90, 180)),
  desc = "Text rotated at positive and negative angles around the red anchor."),

  vcase("text_hadj", "text", function() {
    canvas()
    abline(v = 0.5, col = "red", lwd = 0.5)
    adjs <- c(0, 0.5, 1)
    for (i in seq_along(adjs)) {
      y <- 1 - i / 4
      text(0.5, y, paste0("hadj=", adjs[i]), adj = c(adjs[i], 0), cex = 1.4)
      guide(y)
    }
    points(0.15, 0.5, pch = 3, col = "red")
    text(0.15, 0.5, "rot hadj=1", srt = 60, adj = c(1, 0))
  }, strings = c("hadj=0", "hadj=0.5", "hadj=1", "rot hadj=1"),
  desc = "Horizontal adjustment 0, 0.5 and 1 against the red line."),

  vcase("text_faces", "text", function() {
    canvas()
    fams <- c("sans", "serif", "mono")
    for (f in seq_along(fams)) {
      for (face in 1:4) {
        text((face - 0.5) / 4, 1 - f / 4, paste(fams[f], face), family = fams[f],
             font = face, cex = 1.1)
      }
    }
  }, desc = "Font families sans, serif, mono with faces plain, bold, italic, bold italic."),

  vcase("text_sizes", "text", function() {
    canvas()
    cexs <- c(0.5, 0.75, 1, 1.5, 2, 3)
    ys <- c(0.92, 0.84, 0.74, 0.6, 0.42, 0.12)
    for (i in seq_along(cexs)) {
      text(0.05, ys[i], paste0("Size ", cexs[i]), cex = cexs[i], adj = c(0, 0))
    }
  }, desc = "Text sizes from cex 0.5 to 3."),

  vcase("text_unicode", "text", function() {
    canvas()
    s <- c("\u00E9\u00E8\u00EA \u00F8\u00D8 \u00E5\u00C5 \u00DF \u0141",
           "\u03B1\u03B2\u03B3 \u03A3\u03A9 \u2211\u221E\u2248",
           "\u2190\u2192\u2191 \u2605\u2665 \u20AC\u00A3\u00A5",
           "\u65E5\u672C\u8A9E \uD55C\uAD6D\uC5B4",
           "emoji \U0001F600\U0001F680")
    for (i in seq_along(s)) text(0.5, 1 - i / 6, s[i], cex = 1.3)
  }, desc = "Accented Latin, Greek, math symbols, arrows, CJK and emoji (font coverage differs by platform)."),

  vcase("text_special_chars", "text", function() {
    canvas()
    s <- c("quotes: 'single' \"double\" `back`",
           "slash \\ tilde ~ caret ^",
           "amp & lt < gt > pct % dollar $",
           "hash # under _ braces { }",
           "a~b^c\\d")
    for (i in seq_along(s)) text(0.05, 1 - i / 6, s[i], adj = c(0, 0.5))
  }, strings = c("quotes: 'single' \"double\" `back`", "slash \\ tilde ~ caret ^",
              "amp & lt < gt > pct % dollar $", "hash # under _ braces { }",
              "a~b^c\\d"),
  desc = "Characters that need escaping in SVG, JSON and LaTeX."),

  vcase("text_spaces", "text", function() {
    canvas()
    s <- c("[  leading]", "[trailing  ]", "[a    b]", "   ")
    labs <- c("  leading", "trailing  ", "a    b")
    for (i in seq_along(labs)) {
      text(0.5, 1 - i / 4, labs[i], cex = 1.5, family = "mono")
      text(0.5, 1 - i / 4 - 0.1, s[i], cex = 1.5, family = "mono",
           col = "grey60")
    }
  }, desc = "Leading, trailing and repeated spaces in monospace text (grey reference strings below)."),

  vcase("text_plotmath", "text", function() {
    canvas()
    text(0.5, 0.85, expression(bar(x) == sum(frac(x[i], n), i == 1, n)))
    text(0.5, 0.55, expression(hat(beta) == (X^t * X)^{-1} * X^t * y))
    text(0.25, 0.2, expression(sqrt(alpha^2 + beta[k]^2)), cex = 1.2)
    text(0.75, 0.2, expression(integral(f(x) * dx, a, b)), cex = 1.2)
  }, desc = "Plotmath: fractions, sums, roots, integrals, super- and subscripts."),

  vcase("text_metrics", "text", function() {
    canvas()
    strs <- c("Aqg", "WIDE", "ij |")
    cexs <- c(1.6, 1.2, 2)
    for (i in seq_along(strs)) {
      y <- 1 - i / 4
      w <- strwidth(strs[i], cex = cexs[i])
      h <- strheight(strs[i], cex = cexs[i])
      rect(0.5 - w / 2, y, 0.5 + w / 2, y + h, border = "red", lty = 2)
      text(0.5 - w / 2, y, strs[i], adj = c(0, 0), cex = cexs[i])
    }
  }, desc = "strwidth/strheight boxes (red) must hug the text."),

  # ---- Rasters ---------------------------------------------------------

  vcase("raster_interpolate", "raster", function() {
    canvas()
    rasterImage(checker(4), 0.05, 0.1, 0.45, 0.9, interpolate = FALSE)
    rasterImage(checker(4), 0.55, 0.1, 0.95, 0.9, interpolate = TRUE)
  }, known = list(tikz = "rasters not supported"), desc = "4x4 checkerboard without (left) and with (right) interpolation."),

  vcase("raster_rotated", "raster", function() {
    canvas()
    angles <- c(0, 30, 45, 90)
    for (i in seq_along(angles)) {
      x <- (i - 0.75) / 4
      rasterImage(quad_raster(), x, 0.35, x + 0.12, 0.55, angle = angles[i],
                  interpolate = FALSE)
      points(x, 0.35, pch = 3, col = "black", cex = 1.5)
    }
  }, known = list(tikz = "rasters not supported"),
  desc = "Rasters rotated 0, 30, 45, 90 degrees; R rotates about the bottom-left corner (cross)."),

  vcase("raster_alpha", "raster", function() {
    canvas()
    stripes()
    m <- matrix(rgb(c(1, 0, 0, 0), c(0, 0, 1, 0), c(0, 1, 0, 0),
                    alpha = c(1, 0.6, 0.3, 0)), 2, 2)
    rasterImage(as.raster(m), 0.1, 0.1, 0.9, 0.9, interpolate = FALSE)
  }, known = list(tikz = "rasters not supported"), desc = "Raster with per-pixel alpha 1, 0.6, 0.3 and 0 over stripes."),

  vcase("raster_zero_size", "raster", function() {
    canvas()
    rect(0.05, 0.55, 0.45, 0.95, col = "steelblue", border = NA)
    rasterImage(quad_raster(), 0.5, 0.5, 0.5, 0.5)
    rasterImage(quad_raster(), 0.6, 0.6, 0.6, 0.9)
    # everything below must still appear
    rect(0.55, 0.05, 0.95, 0.45, col = "coral", border = NA)
    symbols(0.25, 0.25, circles = 0.15, inches = FALSE, add = TRUE, bg = "gold")
  }, desc = "Zero-size rasters followed by more drawing. R drops exactly zero-size rasters before they reach the device, so this guards the path but cannot trigger a zero-scale matrix."),

  vcase("raster_image", "raster", function() {
    par(mar = c(0, 0, 0, 0))
    image(volcano, useRaster = TRUE, col = hcl.colors(64), axes = FALSE)
  }, known = list(tikz = "rasters not supported"), desc = "image(useRaster = TRUE) over a full plot region."),

  # ---- Clipping --------------------------------------------------------

  vcase("clip_xpd", "clipping", function() {
    par(mar = c(3, 3, 3, 3))
    plot.new()
    plot.window(c(0, 1), c(0, 1))
    box()
    lines(c(-0.2, 1.2), c(0.2, 0.2), lwd = 4, col = "red", xpd = FALSE)
    lines(c(-0.2, 1.2), c(0.5, 0.5), lwd = 4, col = "blue", xpd = TRUE)
    lines(c(-0.5, 1.5), c(0.8, 0.8), lwd = 4, col = "darkgreen", xpd = NA)
  }, desc = "xpd FALSE (red, plot region), TRUE (blue, figure region), NA (green, device)."),

  vcase("clip_mid_plot", "clipping", function() {
    canvas()
    rect(0.2, 0.2, 0.8, 0.8, border = "grey50", lty = 3)
    clip(0.2, 0.8, 0.2, 0.8)
    symbols(0.5, 0.5, circles = 0.4, inches = FALSE, add = TRUE,
            bg = "lightblue", fg = "blue", lwd = 3)
    clip(0, 1, 0, 1)
    segments(0, 0.5, 1, 0.5, col = "red", lwd = 3)
    clip(0, 0.5, 0, 1)
    rect(0.1, 0.1, 0.9, 0.3, col = "gold", border = NA)
  }, desc = "clip() changed three times mid-plot."),

  vcase("clip_grid_nested", "clipping", function() {
    grid::grid.newpage()
    vp1 <- grid::viewport(0.5, 0.5, 0.8, 0.8, clip = "on")
    grid::pushViewport(vp1)
    grid::grid.rect(gp = grid::gpar(col = "grey40", fill = NA))
    grid::grid.circle(0.5, 0.5, r = 0.7, gp = grid::gpar(fill = "lightblue"))
    vp2 <- grid::viewport(0.8, 0.8, 0.5, 0.5, clip = "on")
    grid::pushViewport(vp2)
    grid::grid.circle(0.5, 0.5, r = 0.6, gp = grid::gpar(fill = "coral"))
    grid::popViewport()
    vp3 <- grid::viewport(0.2, 0.2, 0.4, 0.4, clip = "off")
    grid::pushViewport(vp3)
    grid::grid.circle(0.5, 0.5, r = 0.4, gp = grid::gpar(fill = "gold"))
    grid::popViewport(2)
    grid::grid.lines(c(0, 1), c(0.05, 0.05), gp = grid::gpar(lwd = 3))
  }, desc = "Nested grid viewports with clip on/off."),

  vcase("clip_batch", "clipping", function() {
    # One gTree draws children in viewports with different clips in a
    # single high level call.
    vpc <- function(x) grid::viewport(x, 0.5, 0.3, 0.6, clip = "on")
    kids <- lapply(c(0.2, 0.5, 0.8), function(x) {
      grid::gTree(vp = vpc(x), children = grid::gList(
        grid::circleGrob(0.5, 0.5, r = 0.8, gp = grid::gpar(fill = "steelblue")),
        grid::rectGrob(gp = grid::gpar(fill = NA, lwd = 2))
      ))
    })
    grid::grid.newpage()
    grid::grid.draw(grid::gTree(children = do.call(grid::gList, kids)))
  }, desc = "Clips switched within one grid.draw call; each circle must be clipped to its own box."),

  vcase("clip_base_panels", "clipping", function() {
    par(mfrow = c(1, 2), mar = c(1, 1, 1, 1))
    for (k in 1:2) {
      plot(0, 0, type = "n", xlim = c(0, 1), ylim = c(0, 1), axes = FALSE,
           ann = FALSE)
      box()
      polygon(c(-0.3, 1.3, 0.5), c(-0.3, -0.3, 1.4), col = c("gold", "plum")[k])
      abline(a = 0, b = 1, lwd = 3)
    }
  }, desc = "Two base panels, each clipped to its own plot region."),

  # ---- Realistic -------------------------------------------------------

  vcase("plot_scatter", "realistic", function() {
    set.seed(1)
    x <- rnorm(60)
    y <- x + rnorm(60, sd = 0.5)
    par(mar = c(4, 4, 2, 1))
    plot(x, y, pch = 21, bg = adjustcolor("steelblue", 0.6), main = "Scatter",
         xlab = "x value", ylab = "y value")
    abline(lm(y ~ x), col = "red", lwd = 2)
    legend("topleft", legend = c("data", "fit"), pch = c(21, NA),
           lty = c(NA, 1), col = c("black", "red"),
           pt.bg = adjustcolor("steelblue", 0.6), bty = "n")
  }, width = 360, height = 270, desc = "A typical base scatter plot with axes, title and legend."),

  vcase("plot_barplot", "realistic", function() {
    par(mar = c(3, 3, 2, 1))
    barplot(VADeaths, beside = TRUE, col = hcl.colors(5), main = "Barplot",
            legend.text = TRUE, args.legend = list(x = "topleft", cex = 0.7))
  }, width = 360, height = 270, desc = "Grouped barplot with legend."),

  vcase("plot_hist_boxplot", "realistic", function() {
    set.seed(2)
    par(mfrow = c(1, 2), mar = c(3, 3, 2, 1))
    hist(rnorm(200), col = "lightblue", main = "Histogram")
    boxplot(count ~ spray, data = InsectSprays, col = hcl.colors(6), main = "Boxplot")
  }, width = 360, height = 270, desc = "Histogram and boxplot side by side (mfrow)."),

  vcase("plot_contour_persp", "realistic", function() {
    par(mfrow = c(1, 2), mar = c(1, 1, 2, 1))
    contour(volcano, main = "Contour", axes = FALSE)
    persp(volcano, theta = 30, phi = 25, col = "lightgreen", border = NA,
          shade = 0.5, main = "Persp", box = FALSE)
  }, width = 360, height = 270, desc = "Contour lines with labels and a shaded perspective plot."),

  vcase("plot_filled_contour", "realistic", function() {
    filled.contour(volcano, color.palette = hcl.colors, main = "Filled contour")
  }, width = 360, height = 270, desc = "filled.contour(): layout(), clipping and a key."),

  vcase("test_pattern", "realistic", function() {
    unigd::ugd_test_pattern()
  }, known = list(tikz = "rasters not supported"),
  width = 720, height = 576, desc = "The exported ugd_test_pattern() overview graphic."),

  # ---- Pages -----------------------------------------------------------

  vcase("multipage", "pages", function() {
    for (k in 1:3) {
      canvas()
      rect(0, 0, 1, 1, col = hcl.colors(3)[k], border = NA)
      text(0.5, 0.5, paste("page", k), cex = 3)
    }
  }, strings = list("page 1", "page 2", "page 3"),
  desc = "Three pages; every page must be rendered separately."),

  # ---- Gradients and patterns -------------------------------------------

  vcase("eng_linear_gradient", "patterns", function() {
    grid::grid.newpage()
    grid::grid.rect(width = 0.8, height = 0.6, gp = grid::gpar(
      fill = grid::linearGradient(c("navy", "white", "darkred"))))
  }, known = list(tikz = "patterns: mean stop colour"), desc = "linearGradient fill."),

  vcase("eng_linear_extend", "patterns", function() {
    extend_bands(function(e) grid::linearGradient(
      c("navy", "gold", "darkred"), x1 = 0.4, x2 = 0.6, y1 = 0.5, y2 = 0.5, extend = e))
  }, strings = extends, known = list(tikz = "patterns: mean stop colour"),
  desc = "Short linear gradient with each extend mode (pad, repeat, reflect, none)."),

  vcase("eng_radial_gradient", "patterns", function() {
    grid::grid.newpage()
    grid::grid.circle(r = 0.4, gp = grid::gpar(
      fill = grid::radialGradient(c("white", "steelblue", "navy"))))
  }, known = list(tikz = "patterns: mean stop colour"), desc = "radialGradient fill."),

  vcase("eng_radial_extend", "patterns", function() {
    extend_bands(function(e) grid::radialGradient(
      c("white", "steelblue", "navy"), cx1 = 0.48, cy1 = 0.5, cx2 = 0.5, cy2 = 0.5,
      r2 = grid::unit(12, "mm"), extend = e))
  }, strings = extends, known = list(tikz = "patterns: mean stop colour"),
  desc = "Radial gradient with an offset focus and each extend mode."),

  vcase("eng_gradient_alpha", "patterns", function() {
    canvas()
    stripes()
    grid::grid.rect(width = 0.9, height = 0.35, y = 0.7, gp = grid::gpar(
      col = NA, fill = grid::linearGradient(c("#FF000000", "#FF0000FF", "#0000FF80"),
                                            stops = c(0, 0.3, 1), y1 = 0.5, y2 = 0.5)))
    grid::grid.circle(y = 0.25, r = 0.2, gp = grid::gpar(
      col = NA, fill = grid::radialGradient(c("#00800000", "#008000CC"))))
  }, known = list(tikz = "patterns: mean stop colour"),
  desc = "Colour stops with alpha over a striped backdrop."),

  vcase("eng_gradient_shapes", "patterns", function() {
    grid::grid.newpage()
    g <- grid::linearGradient(c("darkgreen", "gold", "firebrick"))
    grid::grid.rect(0.15, 0.7, 0.25, 0.45, gp = grid::gpar(fill = g))
    grid::grid.circle(0.45, 0.7, 0.13, gp = grid::gpar(fill = g))
    grid::grid.polygon(c(0.65, 0.95, 0.8), c(0.5, 0.5, 0.92), gp = grid::gpar(fill = g))
    grid::grid.path(c(0.1, 0.9, 0.9, 0.1, 0.3, 0.7, 0.7, 0.3),
                    c(0.05, 0.05, 0.4, 0.4, 0.12, 0.12, 0.33, 0.33),
                    id = rep(1:2, each = 4), rule = "evenodd",
                    gp = grid::gpar(fill = grid::radialGradient(c("white", "purple"))))
  }, known = list(tikz = "patterns: mean stop colour"),
  desc = "Gradients on a rect, circle, polygon and a path with a hole."),

  vcase("eng_gradient_per_shape", "patterns", function() {
    grid::grid.newpage()
    grid::grid.circle(c(0.2, 0.5, 0.8), 0.5, r = 0.12, gp = grid::gpar(
      fill = grid::linearGradient(c("navy", "orange"), group = FALSE)))
    grid::pushViewport(grid::viewport(y = 0.15, height = 0.2, angle = 10))
    grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient(
      c("black", "white"), x2 = 1, y2 = 0)))
    grid::popViewport()
  }, known = list(tikz = "patterns: mean stop colour"),
  desc = "A gradient per shape (group = FALSE) and one in a rotated viewport."),

  vcase("eng_pattern", "patterns", function() {
    grid::grid.newpage()
    tile <- grid::circleGrob(r = grid::unit(9, "bigpts"), gp = grid::gpar(fill = "gold"))
    grid::grid.rect(width = 0.8, height = 0.6, gp = grid::gpar(
      fill = grid::pattern(tile, width = grid::unit(24, "bigpts"),
                           height = grid::unit(24, "bigpts"), extend = "repeat")))
  }, known = list(tikz = "patterns: not filled"), desc = "Tiled pattern fill."),

  vcase("eng_pattern_extend", "patterns", function() {
    extend_bands(function(e) grid::pattern(
      tile_grob(30), width = grid::unit(30, "bigpts"), height = grid::unit(30, "bigpts"),
      extend = e))
  }, strings = extends,
  known = list(tikz = "patterns: not filled", `svg*` = "pad tiling drawn once"),
  desc = "Tiling pattern with each extend mode; pad smears the tile's edge pixels."),

  vcase("eng_pattern_nested", "patterns", function() {
    grid::grid.newpage()
    inner <- grid::pattern(grid::circleGrob(r = grid::unit(2, "bigpts"),
                                            gp = grid::gpar(fill = "white", col = NA)),
                           width = grid::unit(6, "bigpts"), height = grid::unit(6, "bigpts"),
                           extend = "repeat")
    # A tile drawn with a gradient, another pattern and a clipped viewport.
    tile <- grid::gTree(children = grid::gList(
      grid::rectGrob(gp = grid::gpar(fill = grid::linearGradient(c("navy", "skyblue")),
                                     col = NA)),
      grid::circleGrob(r = 0.35, gp = grid::gpar(fill = inner, col = "black")),
      grid::rectGrob(0.8, 0.8, 0.5, 0.5, gp = grid::gpar(fill = "firebrick", col = NA),
                     vp = grid::viewport(width = 0.5, height = 0.5, clip = "on"))),
      vp = grid::viewport(width = grid::unit(42, "bigpts"), height = grid::unit(42, "bigpts")))
    grid::grid.rect(width = 0.9, height = 0.8, gp = grid::gpar(
      fill = grid::pattern(tile, width = grid::unit(42, "bigpts"),
                           height = grid::unit(42, "bigpts"), extend = "repeat")))
  }, known = list(tikz = "patterns: not filled"),
  desc = "A tile filled with a gradient and a nested pattern, with clipping inside."),

  vcase("eng_ggplot_gradient", "patterns", function() {
    if (!requireNamespace("ggplot2", quietly = TRUE)) {
      grid::grid.newpage()
      grid::grid.text("ggplot2 not installed")
      return(invisible())
    }
    df <- data.frame(x = c("a", "b", "c"), y = c(3, 5, 2))
    print(ggplot2::ggplot(df, ggplot2::aes(x, y)) +
            ggplot2::geom_col(fill = grid::linearGradient(c("gold", "firebrick"), group = FALSE)) +
            ggplot2::theme(panel.background = ggplot2::element_rect(
              fill = grid::radialGradient(c("white", "grey80")))))
  }, strings = c("a", "b", "c", "0", "1", "2", "3", "4", "5", "x", "y"),
  known = list(tikz = "patterns: mean stop colour"),
  desc = "ggplot2 gradient fills of bars and the panel background."),

  # ---- Clipping paths ----------------------------------------------------

  vcase("eng_clip_path", "clip paths", function() {
    grid::grid.newpage()
    grid::pushViewport(grid::viewport(clip = grid::circleGrob(r = 0.35)))
    grid::grid.rect(gp = grid::gpar(fill = "steelblue"))
    grid::grid.lines(c(0, 1), c(0, 1), gp = grid::gpar(lwd = 8, col = "white"))
    grid::popViewport()
  }, desc = "Circular clipping path."),

  vcase("eng_clip_path_rule", "clip paths", function() {
    grid::grid.newpage()
    rules <- c("winding", "evenodd")
    for (i in 1:2) {
      grid::pushViewport(grid::viewport(x = (i - 0.5) / 2, width = 0.5))
      shape <- grid::gTree(children = grid::gList(
        grid::circleGrob(0.38, 0.5, r = 0.3), grid::circleGrob(0.62, 0.5, r = 0.3)))
      grid::pushViewport(grid::viewport(clip = grid::as.path(shape, rule = rules[i])))
      grid::grid.rect(gp = grid::gpar(fill = "steelblue", col = NA))
      grid::popViewport(2)
    }
  }, desc = "Two overlapping circles as one clipping path: the winding rule fills the overlap, evenodd leaves it out."),

  vcase("eng_clip_path_shapes", "clip paths", function() {
    grid::grid.newpage()
    shapes <- grid::gTree(children = grid::gList(
      grid::rectGrob(0.15, 0.7, 0.2, 0.4),
      grid::circleGrob(0.45, 0.7, 0.12),
      grid::polygonGrob(c(0.65, 0.95, 0.8), c(0.5, 0.5, 0.92)),
      grid::pathGrob(c(0.05, 0.4, 0.4, 0.05, 0.15, 0.3, 0.3, 0.15),
                     c(0.05, 0.05, 0.4, 0.4, 0.15, 0.15, 0.3, 0.3), id = rep(1:2, each = 4)),
      grid::linesGrob(c(0.55, 0.95, 0.75), c(0.05, 0.05, 0.4))))
    grid::pushViewport(grid::viewport(clip = grid::as.path(shapes, rule = "evenodd")))
    grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient(c("navy", "gold")), col = NA))
    grid::popViewport()
  }, known = list(tikz = "patterns: mean stop colour"),
  desc = "A rect, circle, polygon, a path with a hole and an open polyline (filled as if closed) as one evenodd clipping path, around a gradient."),

  vcase("eng_clip_path_nested", "clip paths", function() {
    grid::grid.newpage()
    grid::pushViewport(grid::viewport(clip = grid::circleGrob(r = 0.45)))
    grid::grid.rect(gp = grid::gpar(fill = "grey85", col = NA))
    # A child viewport inherits the path.
    grid::pushViewport(grid::viewport(x = 0.3, width = 0.4, height = 0.8))
    grid::grid.rect(width = 1.2, height = 1.2, gp = grid::gpar(fill = "steelblue", col = NA))
    grid::popViewport()
    # A path in a child replaces the parent's.
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.4, height = 0.8,
                                      clip = grid::rectGrob(width = 0.6, height = 0.6)))
    grid::grid.rect(width = 1.2, height = 1.2, gp = grid::gpar(fill = "darkred", col = NA))
    grid::popViewport()
    # Back in the parent, its path again (reused by reference).
    grid::grid.lines(c(0, 1), c(0.5, 0.5), gp = grid::gpar(lwd = 10, col = "gold"))
    grid::popViewport()
  }, desc = "Nested viewports: a child inherits the clipping path, a child's own path replaces it, popping back restores it."),

  vcase("eng_clip_path_rect", "clip paths", function() {
    grid::grid.newpage()
    # A path inside a clip rectangle replaces the rectangle.
    grid::pushViewport(grid::viewport(x = 0.25, width = 0.4, height = 0.5, clip = "on"))
    grid::grid.rect(gp = grid::gpar(col = "grey50", fill = NA))
    grid::pushViewport(grid::viewport(clip = grid::circleGrob(r = 0.7)))
    grid::grid.rect(width = 2, height = 2, gp = grid::gpar(fill = "steelblue", col = NA))
    grid::popViewport(2)
    # A clip rectangle inside a path replaces the path.
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.4, clip = grid::circleGrob(r = 0.4)))
    grid::grid.rect(gp = grid::gpar(fill = "grey85", col = NA))
    grid::pushViewport(grid::viewport(y = 0.75, width = 1.2, height = 0.3, clip = "on"))
    grid::grid.rect(width = 2, height = 2, gp = grid::gpar(fill = "darkred", col = NA))
    grid::popViewport(2)
  }, desc = "A clipping path inside a clipped viewport replaces its rectangle, and a clipped viewport inside a clipping path replaces the path (as in R's Cairo device)."),

  vcase("eng_clip_path_pattern", "clip paths", function() {
    grid::grid.newpage()
    tile <- grid::gTree(children = grid::gList(
      grid::rectGrob(gp = grid::gpar(fill = "navy", col = NA),
                     vp = grid::viewport(clip = grid::circleGrob(r = 0.4)))),
      vp = grid::viewport(width = grid::unit(24, "bigpts"), height = grid::unit(24, "bigpts")))
    fill <- grid::pattern(tile, width = grid::unit(24, "bigpts"),
                          height = grid::unit(24, "bigpts"), extend = "repeat")
    grid::grid.rect(x = 0.25, width = 0.4, height = 0.8, gp = grid::gpar(fill = fill))
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.4, clip = grid::polygonGrob(
      c(0.5, 1, 0.5, 0), c(0, 0.5, 1, 0.5))))
    grid::grid.rect(gp = grid::gpar(fill = fill, col = NA))
    grid::popViewport()
  }, known = list(tikz = "patterns: not filled"),
  desc = "A clipping path inside a pattern tile, and a pattern clipped by a path."),

  # ---- Masks ------------------------------------------------------------

  vcase("eng_mask", "masks", function() {
    grid::grid.newpage()
    m <- grid::gTree(children = grid::gList(
      grid::circleGrob(0.35, 0.5, r = 0.3, gp = grid::gpar(fill = "black", col = NA)),
      grid::rectGrob(0.78, 0.5, 0.3, 0.8, gp = grid::gpar(fill = "#00000080", col = NA))))
    grid::pushViewport(grid::viewport(mask = m))
    grid::grid.rect(gp = grid::gpar(fill = "darkred", col = NA))
    grid::grid.lines(c(0, 1), c(0, 1), gp = grid::gpar(lwd = 8, col = "white"))
    grid::popViewport()
    grid::grid.circle(0.92, 0.1, r = 0.05, gp = grid::gpar(fill = "navy"))
  }, known = list(tikz = "masks: drawn unmasked"),
  desc = "Alpha mask: a circle and a half transparent band."),

  vcase("eng_mask_luminance", "masks", function() {
    grid::grid.newpage()
    m <- grid::gTree(children = grid::gList(
      grid::rectGrob(gp = grid::gpar(fill = "black", col = NA)),
      grid::circleGrob(0.3, 0.5, r = 0.3, gp = grid::gpar(fill = "white", col = NA)),
      grid::rectGrob(0.75, 0.5, 0.35, 0.7, gp = grid::gpar(fill = "grey50", col = NA)),
      grid::rectGrob(0.75, 0.5, 0.15, 0.3, gp = grid::gpar(fill = "#FFFFFF80", col = NA))))
    grid::pushViewport(grid::viewport(mask = grid::as.mask(m, "luminance")))
    grid::grid.rect(gp = grid::gpar(fill = "steelblue", col = NA))
    grid::grid.rect(width = 0.9, height = 0.9, gp = grid::gpar(fill = NA, lwd = 4))
    grid::popViewport()
  }, known = list(tikz = "masks: drawn unmasked"),
  desc = "Luminance mask: white, grey and half transparent white on black."),

  vcase("eng_mask_shapes", "masks", function() {
    grid::grid.newpage()
    band <- grid::rectGrob(height = 0.5, gp = grid::gpar(fill = "black", col = NA))
    grid::pushViewport(grid::viewport(mask = band))
    grid::grid.rect(0.15, 0.5, 0.2, 0.8, gp = grid::gpar(fill = "gold", lwd = 3))
    grid::grid.circle(0.4, 0.5, r = 0.15, gp = grid::gpar(fill = NA, col = "navy", lwd = 4))
    grid::grid.polygon(c(0.55, 0.7, 0.625), c(0.1, 0.1, 0.9),
                       gp = grid::gpar(fill = "seagreen", col = NA))
    grid::grid.path(c(0.75, 0.95, 0.95, 0.75, 0.8, 0.9, 0.9, 0.8),
                    c(0.1, 0.1, 0.9, 0.9, 0.3, 0.3, 0.7, 0.7), id = rep(1:2, each = 4),
                    rule = "evenodd", gp = grid::gpar(fill = "purple", col = NA))
    grid::grid.lines(c(0.05, 0.95), c(0.05, 0.95), gp = grid::gpar(lwd = 3))
    grid::grid.raster(checker(), x = 0.5, y = 0.85, width = 0.1, height = 0.25,
                      interpolate = FALSE)
    grid::popViewport()
  }, known = list(tikz = "masks: drawn unmasked"),
  desc = "Each kind of shape (fill, stroke, polygon, path, line, raster) through a mask."),

  vcase("eng_mask_gradient", "masks", function() {
    grid::grid.newpage()
    fade <- grid::rectGrob(gp = grid::gpar(col = NA,
      fill = grid::linearGradient(c("black", "transparent"))))
    glow <- grid::circleGrob(r = 0.45, gp = grid::gpar(col = NA,
      fill = grid::radialGradient(c("white", "black"))))
    grid::pushViewport(grid::viewport(x = 0.25, width = 0.45, mask = fade))
    grid::grid.rect(gp = grid::gpar(fill = "darkgreen", col = NA))
    grid::popViewport()
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.45,
                                      mask = grid::as.mask(glow, "luminance")))
    grid::grid.rect(gp = grid::gpar(fill = "purple", col = NA))
    grid::popViewport()
  }, known = list(tikz = "masks: drawn unmasked"),
  desc = "An alpha mask with a linear gradient, a luminance mask with a radial one."),

  vcase("eng_mask_clip", "masks", function() {
    grid::grid.newpage()
    fade <- grid::rectGrob(gp = grid::gpar(col = NA, fill = grid::linearGradient(
      c("black", "transparent"), x1 = 0, y1 = 0.5, x2 = 1, y2 = 0.5)))
    # A clipping path and a mask on one viewport.
    grid::pushViewport(grid::viewport(x = 0.25, width = 0.45, mask = fade,
                                      clip = grid::circleGrob(r = 0.4)))
    grid::grid.rect(gp = grid::gpar(fill = "firebrick", col = NA))
    grid::popViewport()
    # A clipped viewport inside a masked one.
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.45, mask = grid::circleGrob(
      r = 0.45, gp = grid::gpar(fill = "black", col = NA))))
    grid::pushViewport(grid::viewport(height = 0.5, clip = "on"))
    grid::grid.rect(height = 2, gp = grid::gpar(fill = "navy", col = NA))
    grid::popViewport(2)
  }, known = list(tikz = "masks: drawn unmasked"),
  desc = "A mask with a clipping path, and a clipped viewport in a masked one."),

  vcase("eng_mask_pattern", "masks", function() {
    grid::grid.newpage()
    # A mask inside a tile.
    tile <- grid::gTree(children = grid::gList(
      grid::rectGrob(gp = grid::gpar(fill = "navy", col = NA))),
      vp = grid::viewport(width = grid::unit(24, "bigpts"), height = grid::unit(24, "bigpts"),
                          mask = grid::circleGrob(r = 0.4, gp = grid::gpar(fill = "black"))))
    dots <- grid::pattern(tile, width = grid::unit(24, "bigpts"),
                          height = grid::unit(24, "bigpts"), extend = "repeat")
    grid::grid.rect(x = 0.25, width = 0.4, height = 0.8, gp = grid::gpar(fill = dots))
    # A mask drawn with a pattern, masking a gradient.
    stripe <- grid::pattern(grid::rectGrob(width = grid::unit(6, "bigpts"),
                                           gp = grid::gpar(fill = "black", col = NA)),
                            width = grid::unit(12, "bigpts"),
                            height = grid::unit(12, "bigpts"), extend = "repeat")
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.4, height = 0.8,
                                      mask = grid::rectGrob(gp = grid::gpar(fill = stripe,
                                                                            col = NA))))
    grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient(c("gold", "firebrick")),
                                    col = NA))
    grid::popViewport()
  }, known = list(tikz = "patterns: not filled, masks: drawn unmasked"),
  desc = "A mask inside a pattern tile, and a mask drawn with a pattern."),

  vcase("eng_mask_nested", "masks", function() {
    grid::grid.newpage()
    circle <- grid::circleGrob(r = 0.45, gp = grid::gpar(fill = "black", col = NA))
    band <- grid::rectGrob(height = 0.4, gp = grid::gpar(fill = "black", col = NA))
    grid::pushViewport(grid::viewport(x = 0.25, width = 0.45, mask = circle))
    grid::grid.rect(gp = grid::gpar(fill = "grey80", col = NA))
    # A mask set in a masked viewport is drawn through the outer mask.
    grid::pushViewport(grid::viewport(mask = band))
    grid::grid.rect(gp = grid::gpar(fill = "darkorange", col = NA))
    grid::pushViewport(grid::viewport(width = 0.3, height = 0.3, mask = "none"))
    grid::grid.rect(gp = grid::gpar(fill = "black", col = NA))
    grid::popViewport()
    # The band again, by reference.
    grid::grid.rect(width = 0.15, gp = grid::gpar(fill = "navy", col = NA))
    grid::popViewport(2)
    # A mask whose content is masked.
    m <- grid::gTree(children = grid::gList(circle), vp = grid::viewport(mask = band))
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.45, mask = m))
    grid::grid.rect(gp = grid::gpar(fill = "seagreen", col = NA))
    grid::popViewport()
  }, known = list(tikz = "masks: drawn unmasked"),
  desc = "Nested viewports with masks, mask = \"none\", and a mask with a mask inside."),

  vcase("eng_mask_ggplot", "masks", function() {
    if (!requireNamespace("ggplot2", quietly = TRUE)) {
      grid::grid.newpage()
      grid::grid.text("ggplot2 not installed")
      return(invisible())
    }
    df <- data.frame(x = c("a", "b", "c"), y = c(3, 5, 2))
    hatch <- grid::pattern(grid::rectGrob(width = grid::unit(4, "bigpts"),
                                          gp = grid::gpar(fill = "navy", col = NA)),
                           width = grid::unit(8, "bigpts"),
                           height = grid::unit(8, "bigpts"), extend = "repeat")
    # ggplot2 draws a pattern with alpha through an alpha mask in its tile.
    print(ggplot2::ggplot(df, ggplot2::aes(x, y)) +
            ggplot2::geom_col(fill = hatch, alpha = 0.4) +
            ggplot2::theme_minimal())
  }, known = list(tikz = "patterns: not filled"),
  desc = "ggplot2 bars with a pattern fill and alpha (a mask in the tile)."),

  # ---- Groups and compositing -------------------------------------------

  vcase("eng_group", "groups", function() {
    grid::grid.newpage()
    src <- grid::circleGrob(0.6, 0.5, r = 0.25, gp = grid::gpar(fill = "steelblue"))
    dst <- grid::circleGrob(0.4, 0.5, r = 0.25, gp = grid::gpar(fill = "coral"))
    grid::grid.group(src, "xor", dst)
  }, known = list(`svg*` = "compositing: Porter-Duff operators fall back to over",
                  tikz = "compositing: operators fall back to over"),
  desc = "Group compositing with the xor operator."),

  vcase("eng_group_porter_duff", "groups", function() {
    group_grid(c("source", "over", "in", "out", "dest", "dest.over", "dest.in",
                 "dest.out", "dest.atop", "xor"), 5)
  }, width = 400, height = 200,
  known = list(`svg*` = "compositing: Porter-Duff operators fall back to over",
               tikz = "compositing: operators fall back to over"),
  desc = "Porter-Duff operators (a translucent source circle on a square; ragg differs from R's Cairo device for clear and atop, tested in testthat)."),

  vcase("eng_group_blend", "groups", function() {
    group_grid(c("multiply", "screen", "overlay", "darken", "lighten", "color.dodge",
                 "color.burn", "hard.light", "difference", "exclusion", "add",
                 "saturate"), 5)
  }, width = 400, height = 240,
  known = list(`svg*` = "compositing: saturate falls back to over, rsvg draws add (plus-lighter) as over",
               tikz = "compositing: operators fall back to over"),
  desc = "Blend modes, add and saturate (soft.light, where ragg differs from R's Cairo device, is tested in testthat)."),

  vcase("eng_group_shapes", "groups", function() {
    grid::grid.newpage()
    grid::grid.text("behind", gp = grid::gpar(fontsize = 30, col = "grey50"))
    # Each source shape is composited on its own: the circles multiply with
    # each other too. The destination is drawn with "over".
    dst <- grid::gTree(children = grid::gList(
      grid::rectGrob(0.3, 0.55, 0.4, 0.6, gp = grid::gpar(fill = "gold", col = NA)),
      grid::rectGrob(0.45, 0.45, 0.4, 0.5, gp = grid::gpar(fill = "#40A0FF", col = NA))))
    src <- grid::gTree(children = grid::gList(
      grid::circleGrob(0.55, 0.5, r = 0.2, gp = grid::gpar(fill = "#E04040", col = "black",
                                                           lwd = 4)),
      grid::circleGrob(0.7, 0.4, r = 0.2, gp = grid::gpar(fill = "#40C040", col = NA)),
      grid::segmentsGrob(0.1, 0.1, 0.9, 0.9, gp = grid::gpar(lwd = 6, col = "purple"))))
    grid::grid.group(src, "multiply", dst)
  }, known = list(tikz = "compositing: operators fall back to over"),
  desc = "A destination and a source of several shapes (fill, stroke, line) with multiply."),

  vcase("eng_group_transform", "groups", function() {
    grid::grid.newpage()
    g <- grid::gTree(children = grid::gList(
      grid::rectGrob(gp = grid::gpar(fill = "steelblue", col = "black", lwd = 2)),
      grid::circleGrob(0.3, 0.7, r = 0.2, gp = grid::gpar(fill = "gold")),
      grid::linesGrob(c(0.1, 0.9), c(0.1, 0.4), gp = grid::gpar(lwd = 3, col = "darkred"))))
    grid::pushViewport(grid::viewport(0.15, 0.75, 0.2, 0.3))
    grid::grid.define(g, name = "g")
    grid::grid.use("g")
    grid::popViewport()
    # Translated and scaled, rotated, sheared, flipped.
    grid::pushViewport(grid::viewport(0.45, 0.75, 0.3, 0.2))
    grid::grid.use("g")
    grid::popViewport()
    grid::pushViewport(grid::viewport(0.8, 0.7, 0.2, 0.3, angle = 30))
    grid::grid.use("g")
    grid::popViewport()
    grid::pushViewport(grid::viewport(0.2, 0.25, 0.2, 0.3))
    grid::grid.use("g", transform = function(...) {
      grid::viewportTransform(..., shear = grid::groupShear(0.5, 0))
    })
    grid::popViewport()
    grid::pushViewport(grid::viewport(0.6, 0.25, 0.2, 0.3))
    grid::grid.use("g", transform = function(...) {
      grid::viewportTransform(..., flip = grid::groupFlip(TRUE, FALSE))
    })
    grid::popViewport()
  }, desc = "A group used translated, scaled, rotated, sheared and flipped."),

  vcase("eng_group_nested", "groups", function() {
    grid::grid.newpage()
    two <- grid::gTree(children = grid::gList(
      grid::circleGrob(0.4, 0.5, r = 0.2, gp = grid::gpar(fill = "#E04040", col = NA)),
      grid::circleGrob(0.6, 0.5, r = 0.2, gp = grid::gpar(fill = "#E04040", col = NA))))
    bar <- grid::rectGrob(height = 0.15, gp = grid::gpar(fill = "navy", col = NA))
    # The source as a group of its own: its circles are combined with "over"
    # first, then the whole is composited with dest.out.
    grid::pushViewport(grid::viewport(x = 0.25, width = 0.5))
    grid::grid.group(grid::groupGrob(two), "dest.out", bar)
    grid::popViewport()
    # A group defined inside the source of another, and used there.
    inner <- grid::gTree(children = grid::gList(bar,
      grid::groupGrob(grid::circleGrob(r = 0.3, gp = grid::gpar(fill = "gold", col = NA)),
                      "multiply", grid::rectGrob(width = 0.3, gp = grid::gpar(fill = "seagreen",
                                                                             col = NA)))))
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.5))
    grid::grid.group(inner, "over")
    grid::popViewport()
  }, known = list(`svg*` = "compositing: Porter-Duff operators fall back to over",
                  tikz = "compositing: operators fall back to over"),
  desc = "A source made a group of its own, and a group inside a group's source."),

  vcase("eng_group_mask_clip", "groups", function() {
    grid::grid.newpage()
    grid::grid.text("behind", x = 0.25, gp = grid::gpar(fontsize = 24))
    pair <- grid::gTree(children = grid::gList(
      grid::rectGrob(0.4, 0.5, 0.5, 0.5, gp = grid::gpar(fill = "steelblue", col = NA)),
      grid::circleGrob(0.6, 0.5, r = 0.25, gp = grid::gpar(fill = "coral", col = NA))))
    half <- grid::rectGrob(gp = grid::gpar(fill = "#00000080", col = NA))
    # A group in a masked viewport is masked as a whole.
    grid::pushViewport(grid::viewport(x = 0.25, width = 0.5, mask = half))
    grid::grid.group(pair)
    grid::popViewport()
    # A group in a viewport with a clipping path, and a clipped viewport in a
    # group's source.
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.5,
                                      clip = grid::circleGrob(r = 0.4)))
    grid::grid.group(grid::gTree(children = grid::gList(pair,
      grid::rectGrob(gp = grid::gpar(fill = "gold", col = NA),
                     vp = grid::viewport(height = 0.2, clip = "on")))))
    grid::popViewport()
  }, known = list(tikz = "masks: drawn unmasked"),
  desc = "A group masked as a whole, clipped by a path, and with clipping inside."),

  vcase("eng_group_pattern", "groups", function() {
    grid::grid.newpage()
    # A group as the content of a tile (a hole punched with dest.out).
    hole <- grid::groupGrob(grid::rectGrob(width = 0.4, height = 0.4,
                                           gp = grid::gpar(fill = "black", col = NA),
                                           vp = grid::viewport(angle = 45)),
                            "dest.out",
                            grid::circleGrob(r = 0.45, gp = grid::gpar(fill = "black", col = NA)),
                            vp = grid::viewport(width = grid::unit(24, "bigpts"),
                                                height = grid::unit(24, "bigpts")))
    tile <- grid::pattern(hole, width = grid::unit(24, "bigpts"),
                          height = grid::unit(24, "bigpts"), extend = "repeat")
    grid::grid.segments(0, 0.5, 0.5, 0.5, gp = grid::gpar(col = "red", lwd = 4))
    grid::grid.rect(x = 0.25, width = 0.4, height = 0.8, gp = grid::gpar(fill = tile, col = NA))
    # A gradient inside a group, blended.
    grid::pushViewport(grid::viewport(x = 0.75, width = 0.45, height = 0.8))
    grid::grid.group(grid::circleGrob(r = 0.4, gp = grid::gpar(col = NA,
      fill = grid::radialGradient(c("white", "orange")))), "multiply",
      grid::rectGrob(gp = grid::gpar(col = NA, fill = grid::linearGradient(c("navy", "skyblue")))))
    grid::popViewport()
  }, known = list(`svg*` = "compositing: Porter-Duff operators fall back to over",
                  tikz = "patterns: not filled, compositing: operators fall back to over"),
  desc = "A group as a tile, and gradients in a group."),

  vcase("eng_group_ggplot", "groups", function() {
    if (!requireNamespace("ggplot2", quietly = TRUE)) {
      grid::grid.newpage()
      grid::grid.text("ggplot2 not installed")
      return(invisible())
    }
    df <- data.frame(x = c(1, 2, 3, 4), y = c(2, 4, 3, 5))
    p <- ggplot2::ggplot(df, ggplot2::aes(x, y)) + ggplot2::geom_col(fill = "steelblue") +
      ggplot2::theme_classic() +
      ggplot2::theme(plot.background = ggplot2::element_blank())
    grid::grid.newpage()
    # A plot as a group, drawn again squashed and sheared as its shadow.
    grid::pushViewport(grid::viewport(0, 0, 0.6, 1, just = c(0, 0)))
    grid::grid.define(ggplot2::ggplotGrob(p), name = "plot")
    grid::popViewport()
    grid::pushViewport(grid::viewport(0, 0, 0.6, 0.3, just = c(0, 0),
                                      mask = grid::rectGrob(gp = grid::gpar(fill = "#00000040"))))
    grid::grid.use("plot", transform = function(...) {
      grid::viewportTransform(..., shear = grid::groupShear(1, 0))
    })
    grid::popViewport()
    grid::pushViewport(grid::viewport(0, 0, 0.6, 1, just = c(0, 0)))
    grid::grid.use("plot")
    grid::popViewport()
  }, width = 400, height = 300,
  known = list(tikz = "masks: drawn unmasked"),
  desc = "A ggplot2 plot as a group, used twice (masked, squashed and sheared)."),

  # ---- Stroking and filling paths ----------------------------------------

  vcase("eng_stroke_fill_path", "paths", function() {
    grid::grid.newpage()
    g <- grid::gList(grid::circleGrob(0.4, r = 0.25), grid::circleGrob(0.6, r = 0.25))
    grid::grid.fillStroke(grid::gTree(children = g), rule = "evenodd",
                          gp = grid::gpar(fill = "plum", lwd = 3))
  }, desc = "grid.fillStroke() of compound paths."),

  vcase("eng_path_stroke", "paths", function() {
    grid::grid.newpage()
    shapes <- grid::gTree(children = grid::gList(
      grid::rectGrob(0.15, 0.5, 0.2, 0.6),
      grid::circleGrob(0.4, 0.5, r = 0.15),
      grid::polygonGrob(c(0.6, 0.7, 0.65), c(0.2, 0.2, 0.8)),
      grid::linesGrob(c(0.75, 0.85, 0.95), c(0.2, 0.8, 0.2)),
      grid::segmentsGrob(0.05, 0.1, 0.95, 0.1),
      grid::pathGrob(c(0.75, 0.95, 0.95, 0.75), c(0.85, 0.85, 0.95, 0.95))))
    # One path: the gp of the path counts, not that of its shapes.
    grid::grid.stroke(shapes, gp = grid::gpar(col = "darkblue", lwd = 4, linejoin = "mitre",
                                              fill = "red"))
  }, desc = "grid.stroke() of rect, circle, polygon, open polyline, segment and path in one path."),

  vcase("eng_path_fill_rule", "paths", function() {
    grid::grid.newpage()
    # Squares in the same direction, so the rules differ.
    sq <- function(w) grid::polygonGrob(0.5 + c(-w, w, w, -w), 0.5 + c(-w, -w, w, w) * 1.6)
    rings <- grid::gTree(children = grid::gList(sq(0.4), sq(0.25), sq(0.1)))
    grid::grid.fill(rings, rule = "winding", vp = grid::viewport(x = 1 / 6, width = 1 / 3),
                    gp = grid::gpar(fill = "seagreen"))
    grid::grid.fill(rings, rule = "evenodd", vp = grid::viewport(x = 1 / 2, width = 1 / 3),
                    gp = grid::gpar(fill = "seagreen"))
    grid::grid.fillStroke(grid::as.path(rings, rule = "evenodd",
                                        gp = grid::gpar(fill = "gold", col = "black", lwd = 2)),
                          vp = grid::viewport(x = 5 / 6, width = 1 / 3))
  }, desc = "grid.fill() with the winding and evenodd rules, and as.path()."),

  vcase("eng_path_features", "paths", function() {
    grid::grid.newpage()
    two <- grid::gTree(children = grid::gList(grid::circleGrob(0.4, r = 0.3),
                                              grid::circleGrob(0.6, r = 0.3)))
    # A gradient fill.
    grid::grid.fill(two, rule = "evenodd", vp = grid::viewport(x = 0.17, width = 0.33),
                    gp = grid::gpar(fill = grid::linearGradient(c("navy", "orange"))))
    # In a masked viewport, and clipped.
    grid::pushViewport(grid::viewport(x = 0.5, width = 0.33,
                                      mask = grid::rectGrob(height = 0.5,
                                                            gp = grid::gpar(fill = "black"))))
    grid::grid.fillStroke(two, gp = grid::gpar(fill = "plum", lwd = 4))
    grid::popViewport()
    # In a group's source.
    grid::pushViewport(grid::viewport(x = 0.83, width = 0.33))
    grid::grid.group(grid::fillGrob(two, rule = "evenodd", gp = grid::gpar(fill = "coral")),
                     "multiply", grid::rectGrob(width = 0.4, gp = grid::gpar(fill = "skyblue",
                                                                             col = NA)))
    grid::popViewport()
  }, known = list(tikz = "patterns: mean colour, masks: drawn unmasked, compositing: operators fall back to over"),
  desc = "A filled path with a gradient, one through a mask, one in a group."),

  # ---- Glyphs -------------------------------------------------------------

  vcase("eng_glyphs", "glyphs", function() {
    grid::grid.newpage()
    if (!has_textshaping()) {
      grid::grid.text("textshaping not installed")
      return(invisible())
    }
    grid::grid.glyph(shaped_glyphs("Glyphs, shaped", 32), y = 0.65)
    grid::grid.glyph(shaped_glyphs("AVATAR office ffi", 22, col = "darkred"), y = 0.3)
  }, desc = "Glyph runs shaped by textshaping (kerning, ligatures), drawn with grid.glyph()."),

  vcase("eng_glyphs_rot", "glyphs", function() {
    grid::grid.newpage()
    if (!has_textshaping()) {
      grid::grid.text("textshaping not installed")
      return(invisible())
    }
    grid::grid.glyph(shaped_glyphs("Rotated 30", 24, rot = 30), x = 0.3, y = 0.5)
    grid::grid.glyph(shaped_glyphs("Up 90", 20, rot = 90, col = "navy"), x = 0.65, y = 0.5)
    grid::grid.glyph(shaped_glyphs("Down -45", 18, rot = -45, col = "darkgreen"), x = 0.85,
                     y = 0.5)
  }, desc = "Glyph runs rotated: each glyph about its origin, origins along the rotated baseline."),

  vcase("eng_glyphs_fonts", "glyphs", function() {
    grid::grid.newpage()
    if (!has_textshaping()) {
      grid::grid.text("textshaping not installed")
      return(invisible())
    }
    grid::grid.glyph(shaped_glyphs("Serif and Sans", 22, family = "serif"), y = 0.85)
    grid::grid.glyph(shaped_glyphs("Monospace 0O1l", 20, family = "mono", col = "#0000FF"),
                     y = 0.65)
    grid::grid.glyph(shaped_glyphs("Bold italic", 22, weight = "bold", italic = TRUE,
                                   col = "#C0302080"), y = 0.45)
    # fallback fonts from shaping: one run per font
    grid::grid.glyph(shaped_glyphs("Fallback 日本語 Δα", 22),
                     y = 0.2)
  }, desc = "Glyph runs in several fonts and colours, with fallback fonts from shaping."),

  vcase("eng_glyphs_features", "glyphs", function() {
    grid::grid.newpage()
    if (!has_textshaping()) {
      grid::grid.text("textshaping not installed")
      return(invisible())
    }
    word <- function(col = NA) grid::glyphGrob(shaped_glyphs("Glyph", 40, col = col))
    # in a group's source (ragg ignores operators other than over for glyphs;
    # testthat checks multiply against R's Cairo device)
    grid::pushViewport(grid::viewport(x = 0.25, y = 0.75, width = 0.5, height = 0.5))
    grid::grid.group(word("#2060C0A0"), "over",
                     grid::rectGrob(width = 0.6, gp = grid::gpar(fill = "gold", col = NA)))
    grid::popViewport()
    # as a mask
    grid::pushViewport(grid::viewport(x = 0.75, y = 0.75, width = 0.5, height = 0.5,
                                      mask = word()))
    grid::grid.rect(gp = grid::gpar(fill = grid::linearGradient(c("red", "blue")), col = NA))
    grid::popViewport()
    # as a clipping path
    grid::pushViewport(grid::viewport(x = 0.25, y = 0.25, width = 0.5, height = 0.5,
                                      clip = word()))
    grid::grid.rect(gp = grid::gpar(fill = "orange", col = NA))
    grid::grid.segments(0, 0, 1, 1, gp = grid::gpar(lwd = 4))
    grid::popViewport()
    # stroked and filled outlines
    grid::pushViewport(grid::viewport(x = 0.75, y = 0.25, width = 0.5, height = 0.5))
    grid::grid.fillStroke(word(), gp = grid::gpar(fill = "plum", col = "black", lwd = 1.5))
    grid::popViewport()
  }, known = list(tikz = "masks: drawn unmasked, patterns: mean colour"),
  desc = "Glyphs in a group, as a mask, as a clipping path, and stroked and filled."),

  vcase("eng_glyphs_variable", "glyphs", function() {
    grid::grid.newpage()
    file <- variable_font()
    if (getRversion() < "4.6.0" || is.null(file)) {
      grid::grid.text("needs R >= 4.6 and a variable font")
      return(invisible())
    }
    # ragg (the reference) has no variable fonts: there the runs are drawn
    # as the outlines systemfonts gives for the same axes.
    native <- isTRUE(grDevices::dev.capabilities()$variableFonts)
    rows <- list(list(wght = 200), list(wght = 500), list(wght = 800),
                 list(wght = 650, rot = 10, col = "#C03020"))
    for (i in seq_along(rows)) {
      r <- rows[[i]]
      draw_weight_run(file, sprintf("Weight %d", r$wght), r$wght, size = 30,
                      x = 20, y = 225 - 50 * i, rot = r$rot %||% 0, col = r$col %||% "black",
                      native = native)
    }
  }, desc = "A variable font at three weights, and rotated (R >= 4.6; the reference draws systemfonts' outlines).")
)

names(visual_cases) <- vapply(visual_cases, `[[`, "", "name")
