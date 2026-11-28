# Rendering: reference device and unigd renderers.

# Renderers whose output is rasterized at the device's native size; raster
# renderers are asked for zoom = scale instead.
raster_renderers <- c("png", "png-base64", "tiff")

renderer_ext <- function(id) {
  r <- unigd::ugd_renderers()
  ext <- r$ext[r$id == id]
  if (id == "png-base64") ".b64" else ext
}

page_file <- function(dir, case, column, page, ext) {
  file.path(dir, sprintf("%s__%s__p%d%s", case, gsub("[^A-Za-z0-9-]", "_", column),
                         page, ext))
}

# Evaluate `expr`, collecting warnings (muffled) and the error message.
capture <- function(expr) {
  warns <- character()
  err <- NULL
  value <- withCallingHandlers(
    tryCatch(expr, error = function(e) {
      err <<- conditionMessage(e)
      NULL
    }),
    warning = function(w) {
      warns <<- c(warns, conditionMessage(w))
      invokeRestart("muffleWarning")
    }
  )
  list(value = value, error = err, warnings = unique(warns))
}

# Reference: ragg at the same size; returns one file per page.
render_reference <- function(case, dir, scale) {
  pattern <- file.path(dir, sprintf("%s__reference__p%%d.png", case$name))
  ragg::agg_png(pattern, width = case$width * scale, height = case$height * scale,
                res = 72 * scale, units = "px", bg = case$bg)
  dev <- grDevices::dev.cur()
  r <- capture(case$draw())
  if (dev %in% grDevices::dev.list()) grDevices::dev.off(dev)
  files <- Sys.glob(file.path(dir, sprintf("%s__reference__p*.png", case$name)))
  pages <- as.integer(sub(".*__p(\\d+)\\.png$", "\\1", files))
  list(files = files[order(pages)], error = r$error, warnings = r$warnings)
}

# Draw once on a unigd device, then render every page with every renderer.
# Returns a data.frame with one row per page x renderer (zero rows when the
# case recorded no page).
render_unigd <- function(case, renderers, dir, scale) {
  unigd::ugd(width = case$width, height = case$height, bg = case$bg)
  dev <- grDevices::dev.cur()
  on.exit(if (dev %in% grDevices::dev.list()) grDevices::dev.off(dev))
  draw <- capture(case$draw())
  n <- unigd::ugd_state()$hsize
  rows <- list(data.frame(renderer = character(), page = integer(), file = character(),
                          error = character(), warnings = character(),
                          stringsAsFactors = FALSE))
  for (p in seq_len(n)) {
    for (r in renderers) {
      # width/height are output size; zoom scales the content to fit
      zoom <- if (r %in% raster_renderers) scale else 1
      f <- page_file(dir, case$name, r, p, renderer_ext(r))
      out <- capture({
        o <- unigd::ugd_render(page = p, width = case$width * zoom,
                               height = case$height * zoom, zoom = zoom, as = r)
        writeBin(if (is.character(o)) charToRaw(o) else o, f)
      })
      rows[[length(rows) + 1]] <- data.frame(
        renderer = r, page = p, file = if (is.null(out$error)) f else NA_character_,
        error = out$error %||% NA_character_,
        warnings = paste(out$warnings, collapse = "; "), stringsAsFactors = FALSE
      )
    }
  }
  list(outputs = do.call(rbind, rows), pages = n, error = draw$error,
       warnings = draw$warnings)
}
