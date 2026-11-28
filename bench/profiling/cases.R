# Plot cases for the unigd profiling study.
#
# make_case(case, n) returns list(draw = function() ..., setup_s = seconds,
# label = ...). `draw()` must produce exactly one page on the current device.
# Data generation and (for ggplot2) ggplot_build/gtable are done once, outside
# the timed region, so only device-facing work is measured.

CASES <- c("scatter_pch1", "scatter_pch16", "ggplot_point", "lines", "text", "heatmap",
           "matplot", "ggplot_line")

case_sizes <- function(case) {
  switch(case,
    text = c(1e3, 1e4, 1e5, 1e6),
    heatmap = c(1e4, 1e5, 1e6),
    # 50 series of 2000, 2500 and 20000 points: polylines of 32 KiB, 40 KiB
    # and 320 KiB
    matplot = ,
    ggplot_line = c(1e5, 1.25e5, 1e6),
    c(1e4, 1e5, 1e6, 1e7)
  )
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
    matplot = {
      m <- apply(matrix(rnorm(n), ncol = 50), 2, cumsum)
      function() graphics::matplot(m, type = "l")
    },
    ggplot_line = {
      k <- n %/% 50
      df <- data.frame(x = rep(seq_len(k), 50), y = cumsum(rnorm(50 * k)),
                       g = rep(seq_len(50), each = k))
      grDevices::pdf(NULL)
      g <- ggplot2::ggplotGrob(ggplot2::ggplot(df, ggplot2::aes(x, y, group = g)) +
                                 ggplot2::geom_line(linewidth = 0.3))
      grDevices::dev.off()
      rm(df)
      function() {
        grid::grid.newpage()
        grid::grid.draw(g)
      }
    },
    heatmap = {
      m <- heat_matrix(n)
      function() image(m, useRaster = FALSE)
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
