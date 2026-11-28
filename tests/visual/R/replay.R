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

replay_json <- function(json_file, out, scale) {
  doc <- jsonlite::fromJSON(json_file, simplifyVector = FALSE)
  W <- doc$w
  H <- doc$h
  ragg::agg_png(out, width = W * scale, height = H * scale, res = 72 * scale,
                units = "px", bg = doc$fill)
  on.exit(grDevices::dev.off())
  u <- function(v) grid::unit(v, "bigpts")
  X <- function(x) u(x)
  Y <- function(y) u(H - y)
  clips <- doc$clips
  clip_of <- function(id) {
    for (c in clips) if (c$id == id) return(c)
    NULL
  }
  grid::grid.newpage()
  for (dc in doc$draw_calls) {
    c <- clip_of(dc$clip_id)
    if (!is.null(c)) {
      grid::pushViewport(grid::viewport(u(c$x), u(H - c$y - c$h), u(c$w), u(c$h),
                                        just = c(0, 0), clip = "on"))
      grid::pushViewport(grid::viewport(u(-c$x), u(-(H - c$y - c$h)), u(W), u(H),
                                        just = c(0, 0)))
    }
    switch(dc$type,
      rect = grid::grid.rect(X(dc$x), Y(dc$y), u(dc$w), u(dc$h), just = c(0, 1),
                             gp = json_gpar(dc$line, dc$fill %||% NA)),
      circle = grid::grid.circle(X(dc$x), Y(dc$y), u(dc$r),
                                 gp = json_gpar(dc$line, dc$fill)),
      line = grid::grid.segments(X(dc$x0), Y(dc$y0), X(dc$x1), Y(dc$y1),
                                 gp = json_gpar(dc$line)),
      polyline = {
        p <- do.call(rbind, dc$points)
        grid::grid.lines(X(unlist(p[, 1])), Y(unlist(p[, 2])), gp = json_gpar(dc$line))
      },
      polygon = {
        p <- do.call(rbind, dc$points)
        grid::grid.polygon(X(unlist(p[, 1])), Y(unlist(p[, 2])),
                           gp = json_gpar(dc$line, dc$fill))
      },
      path = {
        p <- do.call(rbind, dc$points)
        grid::grid.path(X(unlist(p[, 1])), Y(unlist(p[, 2])),
                        id.lengths = unlist(dc$nper), rule = dc$rule %||% "winding",
                        gp = json_gpar(dc$line, dc$fill))
      },
      text = {
        face <- (if (dc$weight >= 700) 2L else 1L) + (if (isTRUE(dc$italic)) 2L else 0L)
        face <- c(1L, 2L, 3L, 4L)[face]
        grid::grid.text(dc$str, X(dc$x), Y(dc$y), rot = dc$rot, hjust = dc$hadj,
                        vjust = 0, gp = grid::gpar(
                          col = dc$col, fontfamily = dc$font_family,
                          fontsize = dc$fontsize, fontface = face))
      },
      raster = {
        if (dc$w > 0 && dc$h > 0 && nzchar(dc$raster$data)) {
          img <- png::readPNG(jsonlite::base64_dec(dc$raster$data))
          # R rotates about the bottom-left corner
          grid::pushViewport(grid::viewport(X(dc$x), Y(dc$y + dc$h), u(dc$w), u(dc$h),
                                            just = c(0, 0), angle = dc$rot))
          grid::grid.raster(img, interpolate = dc$interpolate %||% TRUE,
                            width = grid::unit(1, "npc"), height = grid::unit(1, "npc"))
          grid::popViewport()
        }
      }
    )
    if (!is.null(c)) grid::popViewport(2)
  }
  list(file = out, note = "")
}

`%||%` <- function(a, b) if (is.null(a)) b else a
