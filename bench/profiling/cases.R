# Plot cases for the unigd profiling study.
#
# make_case(case, n) returns list(draw = function() ..., setup_s = seconds,
# label = ...). `draw()` must produce exactly one page on the current device.
# Data generation and (for ggplot2) ggplot_build/gtable are done once, outside
# the timed region, so only device-facing work is measured.

CASES <- c("scatter_pch1", "scatter_pch16", "ggplot_point", "lines", "text", "heatmap")

case_sizes <- function(case) {
  switch(case,
    text = c(1e3, 1e4, 1e5, 1e6),
    heatmap = c(1e4, 1e5, 1e6),
    c(1e4, 1e5, 1e6, 1e7)
  )
}

# Cases of the draw-list study (P5, see p5/run_p5.R) and their sizes. n is
# points, labels, cells or (polylines_many) series of 50 points.
P5_CASES <- list(
  scatter_pch1 = c(1e5, 1e6, 1e7),
  scatter_percol = c(1e5, 1e6, 1e7),
  ggplot_group_interleaved = c(1e5, 1e6),
  ggplot_group_sorted = c(1e5, 1e6),
  text = c(1e4, 1e5, 1e6),
  lines = c(1e6),
  polylines_many = c(1e3, 1e4),
  heatmap = c(1e4, 1e5, 1e6),
  heatmap_irregular = c(1e4),
  heatmap_na = c(1e4),
  ggplot_tile = c(1e4),
  stats_heatmap = c(1e4)
)

# Throwaway device for ggplotGrob's text metrics, so no Rplots.pdf is written.
gg_grob <- function(p) {
  grDevices::pdf(NULL)
  on.exit(grDevices::dev.off())
  ggplot2::ggplotGrob(p)
}

gg_group_case <- function(n, sorted) {
  df <- data.frame(x = rnorm(n), y = rnorm(n),
                   g = sample(c("a", "b", "c", "d", "e"), n, replace = TRUE))
  if (sorted) df <- df[order(df$g), ]
  g <- gg_grob(ggplot2::ggplot(df, ggplot2::aes(x, y, colour = g)) +
                 ggplot2::geom_point(size = 0.5))
  function() {
    grid::grid.newpage()
    grid::grid.draw(g)
  }
}

# A matrix of about n cells, as square as possible.
heat_matrix <- function(n) {
  nr <- round(sqrt(n))
  matrix(runif(nr * ceiling(n / nr)), nr)
}

make_case <- function(case, n) {
  set.seed(42)
  t0 <- proc.time()[["elapsed"]]
  n <- as.integer(n)
  draw <- switch(case,
    scatter_pch1 = {
      x <- rnorm(n)
      y <- rnorm(n)
      function() plot(x, y)
    },
    scatter_pch16 = {
      x <- rnorm(n)
      y <- rnorm(n)
      function() plot(x, y, pch = 16, cex = 0.5)
    },
    ggplot_point = {
      df <- data.frame(x = rnorm(n), y = rnorm(n))
      p <- ggplot2::ggplot(df, ggplot2::aes(x, y)) +
        ggplot2::geom_point(size = 0.5)
      # ggplotGrob needs an open device for text metrics; use a throwaway one
      # so no Rplots.pdf is written.
      grDevices::pdf(NULL)
      g <- ggplot2::ggplotGrob(p)
      grDevices::dev.off()
      rm(p, df)
      function() {
        grid::grid.newpage()
        grid::grid.draw(g)
      }
    },
    lines = {
      y <- cumsum(rnorm(n))
      function() plot(y, type = "l")
    },
    text = {
      x <- runif(n)
      y <- runif(n)
      lab <- paste0("L", seq_len(n))
      function() {
        plot.new()
        plot.window(xlim = c(0, 1), ylim = c(0, 1))
        text(x, y, labels = lab, cex = 0.7)
      }
    },
    scatter_percol = {
      x <- rnorm(n)
      y <- rnorm(n)
      col <- grDevices::rgb(runif(n), runif(n), runif(n))
      function() plot(x, y, pch = 16, cex = 0.5, col = col)
    },
    ggplot_group_interleaved = gg_group_case(n, sorted = FALSE),
    ggplot_group_sorted = gg_group_case(n, sorted = TRUE),
    polylines_many = {
      # matplot cycles col and lty per series, so every polyline restyles.
      m <- apply(matrix(rnorm(50 * n), 50), 2, cumsum)
      function() graphics::matplot(m, type = "l")
    },
    # One rect per cell, each with its own fill.
    heatmap = {
      m <- heat_matrix(n)
      function() image(m, useRaster = FALSE)
    },
    heatmap_irregular = {
      m <- heat_matrix(n)
      x <- cumsum(runif(nrow(m) + 1))
      y <- cumsum(runif(ncol(m) + 1))
      function() image(x, y, m, useRaster = FALSE)
    },
    heatmap_na = {
      m <- heat_matrix(n)
      m[sample(length(m), length(m) %/% 5)] <- NA
      function() image(m, useRaster = FALSE)
    },
    ggplot_tile = {
      m <- heat_matrix(n)
      df <- data.frame(x = c(row(m)), y = c(col(m)), z = c(m))
      g <- gg_grob(ggplot2::ggplot(df, ggplot2::aes(x, y, fill = z)) +
                     ggplot2::geom_tile())
      function() {
        grid::grid.newpage()
        grid::grid.draw(g)
      }
    },
    stats_heatmap = {
      m <- heat_matrix(n)
      function() stats::heatmap(m)
    },
    stop("unknown case: ", case)
  )
  list(draw = draw, setup_s = proc.time()[["elapsed"]] - t0, case = case, n = n)
}

# Same draw code with the per-primitive loop removed, to isolate fixed R-level
# overhead (axes, labels, ranges). NULL when not meaningful.
make_frame_only <- function(case, n) {
  set.seed(42)
  n <- as.integer(n)
  switch(case,
    scatter_pch1 = ,
    scatter_pch16 = {
      x <- rnorm(n)
      y <- rnorm(n)
      function() plot(x, y, type = "n")
    },
    lines = {
      y <- cumsum(rnorm(n))
      function() plot(y, type = "n")
    },
    NULL
  )
}
