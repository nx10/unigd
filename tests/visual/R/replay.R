# Replay the JSON renderer's draw calls on ragg, so the JSON output can be
# checked pixel by pixel. Fields the JSON does not carry fall back to R
# defaults; that loss shows up in the diff.

json_lty <- function(lty) {
  if (lty == -1) return("blank")
  if (lty == 0) return("solid")
  d <- integer()
  while (lty > 0) {
    d <- c(d, bitwAnd(lty, 15L))
    lty <- bitwShiftR(lty, 4L)
  }
  paste(sprintf("%X", d), collapse = "")
}

# A NULL fill is left out, so the shape inherits the pattern of its viewport.
json_gpar <- function(line, fill = NA) {
  if (is.null(line)) return(grid::gpar(col = NA, fill = fill))
  lend <- c("round", "butt", "square")[line$lend]
  ljoin <- c("round", "mitre", "bevel")[line$ljoin]
  grid::gpar(col = if (line$lty == -1) NA else line$col, fill = fill,
             lwd = line$lwd, lty = json_lty(line$lty),
             lineend = if (length(lend) && !is.na(lend)) lend else "round",
             linejoin = if (length(ljoin) && !is.na(ljoin)) ljoin else "round",
             linemitre = max(1, line$lmitre))
}

json_group_count <- new.env()
json_group_count$n <- 0L

# Grobs that draw a page (or tile, mask, or group) of the JSON output in a viewport
# of the page's size. A pattern fill is set on a viewport of that size, so grid
# resolves it in page coordinates.
json_grobs <- function(page, W, H) {
  u <- function(v) grid::unit(v, "bigpts")
  X <- function(x) u(x)
  Y <- function(y) u(H - y)
  frame <- function(...) grid::viewport(0, 0, W, H, default.units = "bigpts",
                                        just = c(0, 0), ...)
  clip_of <- function(id) {
    for (c in page$clips) if (c$id == id) return(c)
    NULL
  }
  pattern_of <- function(p) {
    cols <- vapply(p$stops, function(s) s$col, "")
    stops <- vapply(p$stops, function(s) s$offset, 0)
    switch(p$type,
      linear_gradient = grid::linearGradient(cols, stops, X(p$x1), Y(p$y1), X(p$x2),
                                             Y(p$y2), extend = p$extend),
      radial_gradient = grid::radialGradient(cols, stops, X(p$cx1), Y(p$cy1), u(p$r1),
                                             X(p$cx2), Y(p$cy2), u(p$r2),
                                             extend = p$extend),
      tiling = grid::pattern(grid::gTree(children = json_grobs(p, W, H)), X(p$x),
                             Y(p$y + p$h), u(p$w), u(p$h), just = c(0, 0),
                             extend = p$extend)
    )
  }
  shape <- function(dc) {
    fill <- if (is.null(dc$pattern)) dc$fill %||% NA else NULL
    gp <- json_gpar(dc$line, fill)
    switch(dc$type,
      rect = grid::rectGrob(X(dc$x), Y(dc$y), u(dc$w), u(dc$h), just = c(0, 1), gp = gp),
      circle = grid::circleGrob(X(dc$x), Y(dc$y), u(dc$r), gp = gp),
      line = grid::segmentsGrob(X(dc$x0), Y(dc$y0), X(dc$x1), Y(dc$y1), gp = gp),
      polyline = {
        p <- do.call(rbind, dc$points)
        grid::linesGrob(X(unlist(p[, 1])), Y(unlist(p[, 2])), gp = gp)
      },
      polygon = {
        p <- do.call(rbind, dc$points)
        grid::polygonGrob(X(unlist(p[, 1])), Y(unlist(p[, 2])), gp = gp)
      },
      path = {
        p <- do.call(rbind, dc$points)
        grid::pathGrob(X(unlist(p[, 1])), Y(unlist(p[, 2])),
                       id.lengths = unlist(dc$nper), rule = dc$rule %||% "winding",
                       gp = gp)
      },
      text = {
        face <- (if (dc$weight >= 700) 2L else 1L) + (if (isTRUE(dc$italic)) 2L else 0L)
        face <- c(1L, 2L, 3L, 4L)[face]
        grid::textGrob(dc$str, X(dc$x), Y(dc$y), rot = dc$rot, hjust = dc$hadj,
                       vjust = 0, gp = grid::gpar(
                         col = dc$col, fontfamily = dc$font_family,
                         fontsize = dc$fontsize, fontface = face))
      },
      # grid resolves a pattern of a path in the path's box: a pattern fill
      # is a rect of the frame through the path as a clipping path instead.
      stroke_fill = if (is.null(dc$pattern)) {
        grid::fillStrokeGrob(outline_tree(dc$path), rule = dc$path$rule, gp = gp)
      } else {
        grid::gList(
          grid::rectGrob(gp = grid::gpar(col = NA), vp = frame(clip = clip_path(dc$path))),
          grid::strokeGrob(outline_tree(dc$path), gp = json_gpar(dc$line, NA)))
      },
      # Defined and used under a name of its own, with the transformation in
      # device units (pixels at the scale of the reference).
      group = {
        g <- page$groups[[dc$group + 1]]
        tree <- function(p) if (!is.null(p)) grid::gTree(children = json_grobs(p, W, H))
        json_group_count$n <- json_group_count$n + 1L
        name <- paste0("json_group_", json_group_count$n)
        t <- unlist(dc$transform)
        s <- grDevices::dev.size("px")[1] / W
        m <- matrix(c(t[1], t[3], t[5] * s, t[2], t[4], t[6] * s, 0, 0, 1), 3)
        grid::gTree(children = grid::gList(
          grid::defineGrob(tree(g$source), g$op, tree(g$destination), coords = FALSE,
                           name = name),
          grid::useGrob(name, transform = function(...) m)))
      },
      # The glyph IDs of the font file at their origins (bigpts, y up from
      # the bottom left of the page).
      glyphs = {
        f <- dc$font
        g <- dc$glyphs
        # ragg has no variable fonts: the outlines systemfonts gives for the
        # axes instead.
        if (!is.null(f$variations) && !isTRUE(grDevices::dev.capabilities()$variableFonts)) {
          var <- do.call(systemfonts::font_variation, f$variations)
          a <- dc$rot / 180 * pi
          paths <- lapply(g, function(e) {
            o <- systemfonts::glyph_outline(e$id, f$file, f$index, size = dc$size,
                                            tolerance = 0.05, variation = var)
            if (!nrow(o)) return(NULL)
            grid::pathGrob(e$x + o$x * cos(a) - o$y * sin(a),
                           H - e$y + o$x * sin(a) + o$y * cos(a), id = o$contour,
                           rule = "winding", default.units = "bigpts",
                           gp = grid::gpar(fill = dc$col, col = NA))
          })
          return(grid::gTree(children = do.call(grid::gList, Filter(Negate(is.null), paths))))
        }
        font <- if (is.null(f$variations)) {
          grDevices::glyphFont(f$file, f$index, f$family, f$weight, f$style)
        } else {
          grDevices::glyphFont(f$file, f$index, f$family, f$weight, f$style,
                               # doubles: ragg 1.6.0 misreads integer axes
                               variations = do.call(grDevices::glyphFontVariation,
                                                    lapply(f$variations, as.double)))
        }
        info <- grDevices::glyphInfo(
          vapply(g, function(e) e$id, 0), vapply(g, function(e) e$x, 0),
          H - vapply(g, function(e) e$y, 0), 1L, dc$size, grDevices::glyphFontList(font),
          grDevices::glyphWidth(1), grDevices::glyphHeight(1),
          grDevices::glyphAnchor(0, "left"), grDevices::glyphAnchor(0, "bottom"),
          col = dc$col, rot = dc$rot)
        grid::glyphGrob(info, X(0), Y(H), hjust = "left", vjust = "bottom")
      },
      raster = {
        if (dc$w > 0 && dc$h > 0 && nzchar(dc$raster$data)) {
          img <- png::readPNG(jsonlite::base64_dec(dc$raster$data))
          # R rotates about the bottom-left corner
          grid::rasterGrob(img, interpolate = dc$interpolate %||% TRUE,
                           width = grid::unit(1, "npc"), height = grid::unit(1, "npc"),
                           vp = grid::viewport(X(dc$x), Y(dc$y + dc$h), u(dc$w), u(dc$h),
                                               just = c(0, 0), angle = dc$rot))
        }
      }
    )
  }
  # A clipping path: its outlines as one path (the rule of the clip applies).
  # Outlines have no style; they get a line, as the engine skips polylines
  # without one.
  outline_line <- list(col = "#000000", lwd = 1, lty = 0, lend = 1, ljoin = 1, lmitre = 10)
  outline_tree <- function(path) {
    outlines <- lapply(path$outlines, function(o) shape(c(o, list(line = outline_line))))
    grid::gTree(children = do.call(grid::gList, outlines))
  }
  clip_path <- function(path) grid::as.path(outline_tree(path), rule = path$rule)
  one <- function(dc) {
    g <- shape(dc)
    if (is.null(g)) return(NULL)
    vps <- list()
    # The pattern first: ragg leaves the clip of a tile set, the clip viewport
    # sets it again.
    if (!is.null(dc$pattern)) {
      vps <- list(frame(gp = grid::gpar(fill = pattern_of(page$patterns[[dc$pattern + 1]]))))
    }
    # The mask first, so its content is not clipped; the viewports inside
    # inherit it.
    if (!is.null(dc$mask)) {
      m <- page$masks[[dc$mask + 1]]
      mask <- grid::as.mask(grid::gTree(children = json_grobs(m, W, H)), m$type)
      vps <- c(list(frame(mask = mask)), vps)
    }
    c <- clip_of(dc$clip_id)
    if (!is.null(c$path)) {
      vps <- c(vps, list(frame(clip = clip_path(c$path))))
    } else if (!is.null(c)) {
      vps <- c(vps, list(grid::viewport(u(c$x), u(H - c$y - c$h), u(c$w), u(c$h),
                                        just = c(0, 0), clip = "on"),
                         grid::viewport(u(-c$x), u(-(H - c$y - c$h)), u(W), u(H),
                                        just = c(0, 0))))
    }
    if (length(vps)) g <- grid::gTree(children = grid::gList(g), vp = do.call(grid::vpStack, vps))
    g
  }
  do.call(grid::gList, Filter(Negate(is.null), lapply(page$draw_calls, one)))
}

replay_json <- function(json_file, out, scale) {
  doc <- jsonlite::fromJSON(json_file, simplifyVector = FALSE)
  ragg::agg_png(out, width = doc$w * scale, height = doc$h * scale, res = 72 * scale,
                units = "px", bg = doc$fill)
  on.exit(grDevices::dev.off())
  grid::grid.newpage()
  grid::grid.draw(grid::gTree(children = json_grobs(doc, doc$w, doc$h)))
  list(file = out, note = "")
}

`%||%` <- function(a, b) if (is.null(a)) b else a
