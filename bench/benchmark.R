# Benchmark of unigd against other R graphics devices (see run.R).
# Requires bench and unigd. Optional: svglite, ragg, Cairo, ggplot2.

# Test plots, as functions that draw one page on the current device.
bench_plots <- function() {
  set.seed(42)
  scatter_small_x <- rnorm(100)
  scatter_small_y <- rnorm(100)
  scatter_large_x <- rnorm(10000)
  scatter_large_y <- rnorm(10000)
  lines_mat <- matrix(cumsum(rnorm(5000)), ncol = 5)
  poly_data <- data.frame(
    x = runif(50, 0, 8),
    y = runif(50, 0, 8),
    w = runif(50, 0.5, 2),
    h = runif(50, 0.5, 2),
    col = sample(grDevices::hcl.colors(10, alpha = 0.4), 50, replace = TRUE)
  )
  text_x <- runif(200, 0, 10)
  text_y <- runif(200, 0, 10)
  text_labels <- paste0("L", seq_len(200))
  text_cex <- runif(200, 0.5, 2)

  plots <- list(
    scatter_small = function() {
      plot(scatter_small_x, scatter_small_y,
           main = "Small Scatter", xlab = "x", ylab = "y")
    },
    scatter_large = function() {
      plot(scatter_large_x, scatter_large_y,
           main = "Large Scatter", xlab = "x", ylab = "y", pch = ".")
    },
    lines = function() {
      matplot(lines_mat, type = "l", lty = 1, lwd = 1.5,
              main = "Time Series", xlab = "t", ylab = "value")
      legend("topleft", legend = paste("S", 1:5),
             col = 1:5, lty = 1, cex = 0.8)
    },
    polygons = function() {
      plot.new()
      plot.window(xlim = c(0, 10), ylim = c(0, 10))
      for (i in seq_len(nrow(poly_data))) {
        rect(poly_data$x[i], poly_data$y[i],
             poly_data$x[i] + poly_data$w[i],
             poly_data$y[i] + poly_data$h[i],
             col = poly_data$col[i], border = NA)
      }
      title("Overlapping Polygons")
    },
    text_heavy = function() {
      plot.new()
      plot.window(xlim = c(0, 10), ylim = c(0, 10))
      text(text_x, text_y, labels = text_labels, cex = text_cex)
      title("Text Heavy")
    }
  )
  if (requireNamespace("ggplot2", quietly = TRUE)) {
    gg_df <- data.frame(
      x = rep(rnorm(200), 4),
      y = rep(rnorm(200), 4) + rep(c(0, 1, 2, 3), each = 200),
      facet = rep(paste("Panel", 1:4), each = 200)
    )
    plots$ggplot_complex <- function() {
      p <- ggplot2::ggplot(gg_df, ggplot2::aes(x, y)) +
        ggplot2::geom_point(alpha = 0.5) +
        ggplot2::geom_smooth(method = "loess", formula = y ~ x) +
        ggplot2::facet_wrap(~facet) +
        ggplot2::theme_minimal()
      print(p)
    }
  }
  plots
}

# Devices per format. Each is a function(plot_fn) that opens the device,
# draws, closes it and returns the output file size in bytes. Devices that
# are not available are left out. Raster output
# is 720 x 576 px, vector output 10 x 8 in (the same at 72 dpi).
bench_devices <- function() {
  has <- function(pkg) requireNamespace(pkg, quietly = TRUE)
  windows <- .Platform$OS.type == "windows"
  cairo <- capabilities("cairo")
  ugd_has <- function(renderer) renderer %in% unigd::ugd_renderers()$id
  px_w <- 720
  px_h <- 576
  in_w <- 10
  in_h <- 8

  # `file_arg`: the device's name for the output path.
  traditional <- function(device_fn, ext, file_arg = "filename", ...) {
    args <- list(...)
    function(plot_fn) {
      f <- tempfile(fileext = paste0(".", ext))
      on.exit(unlink(f), add = TRUE)
      do.call(device_fn, c(stats::setNames(list(f), file_arg), args))
      dev <- dev.cur()
      on.exit(if (dev %in% dev.list()) dev.off(dev), add = TRUE, after = FALSE)
      plot_fn()
      dev.off(dev)
      file.size(f)
    }
  }
  unigd <- function(renderer, width = px_w, height = px_h) {
    if (!ugd_has(renderer)) return(NULL)
    function(plot_fn) {
      f <- tempfile(fileext = paste0(".", renderer))
      on.exit(unlink(f), add = TRUE)
      unigd::ugd(width = width, height = height)
      dev <- dev.cur()
      on.exit(if (dev %in% dev.list()) dev.off(dev), add = TRUE, after = FALSE)
      plot_fn()
      unigd::ugd_save(file = f, as = renderer)
      dev.off(dev)
      file.size(f)
    }
  }

  svg <- list()
  if (cairo) {
    svg$`svg()` <- traditional(grDevices::svg, "svg", width = in_w, height = in_h)
  }
  if (has("svglite")) {
    svg$`svglite::svglite()` <- traditional(svglite::svglite, "svg",
                                            width = in_w, height = in_h)
  }
  if (has("Cairo")) {
    svg$`Cairo::CairoSVG()` <- traditional(Cairo::CairoSVG, "svg", "file",
                                           width = in_w, height = in_h)
  }
  svg$unigd <- unigd("svg", in_w * 72, in_h * 72)

  png <- list()
  if (windows) {
    png$`png(type = "windows")` <- traditional(grDevices::png, "png",
                                               width = px_w, height = px_h,
                                               type = "windows")
  }
  if (cairo) {
    png$`png(type = "cairo")` <- traditional(grDevices::png, "png",
                                             width = px_w, height = px_h,
                                             type = "cairo")
  }
  if (has("ragg")) {
    png$`ragg::agg_png()` <- traditional(ragg::agg_png, "png",
                                         width = px_w, height = px_h)
  }
  if (has("Cairo")) {
    png$`Cairo::CairoPNG()` <- traditional(Cairo::CairoPNG, "png",
                                           width = px_w, height = px_h)
  }
  png$unigd <- unigd("png")

  pdf <- list()
  pdf$`pdf()` <- traditional(grDevices::pdf, "pdf", "file",
                             width = in_w, height = in_h)
  if (cairo) {
    pdf$`cairo_pdf()` <- traditional(grDevices::cairo_pdf, "pdf",
                                     width = in_w, height = in_h)
  }
  if (has("Cairo")) {
    pdf$`Cairo::CairoPDF()` <- traditional(Cairo::CairoPDF, "pdf", "file",
                                           width = in_w, height = in_h)
  }
  pdf$unigd <- unigd("pdf", in_w * 72, in_h * 72)

  tiff <- list()
  if (windows) {
    tiff$`tiff(type = "windows")` <- traditional(grDevices::tiff, "tiff",
                                                 width = px_w, height = px_h,
                                                 type = "windows")
  }
  if (cairo) {
    tiff$`tiff(type = "cairo")` <- traditional(grDevices::tiff, "tiff",
                                               width = px_w, height = px_h,
                                               type = "cairo")
  }
  if (has("ragg")) {
    tiff$`ragg::agg_tiff()` <- traditional(ragg::agg_tiff, "tiff",
                                           width = px_w, height = px_h)
  }
  if (has("Cairo")) {
    tiff$`Cairo::CairoTIFF()` <- traditional(Cairo::CairoTIFF, "tiff",
                                             width = px_w, height = px_h)
  }
  tiff$unigd <- unigd("tiff")

  groups <- list(SVG = svg, PNG = png, PDF = pdf, TIFF = tiff)
  lapply(groups, function(g) Filter(Negate(is.null), g))
}

# Devices of a format take turns in each iteration, so changes in machine
# load hit all of them alike.
run_benchmarks <- function(iterations = 15) {
  stopifnot(requireNamespace("bench", quietly = TRUE),
            requireNamespace("unigd", quietly = TRUE))
  plots <- bench_plots()
  groups <- bench_devices()

  results <- list()
  for (group_name in names(groups)) {
    devices <- groups[[group_name]]
    message("=== ", group_name, " ===")
    for (plot_name in names(plots)) {
      plot_fn <- plots[[plot_name]]
      message("  ", plot_name)
      devs <- devices
      # Warm-up run, which also gives the file size. A device that fails
      # is left out of this plot.
      sizes <- vapply(names(devs), function(name) {
        tryCatch(devs[[name]](plot_fn), error = function(e) {
          message("    ", name, " failed: ", conditionMessage(e))
          NA_real_
        })
      }, numeric(1))
      times <- matrix(NA_real_, iterations, length(devs))
      for (i in seq_len(iterations)) {
        for (d in which(!is.na(sizes))) {
          t0 <- bench::hires_time()
          ok <- tryCatch({
            devs[[d]](plot_fn)
            TRUE
          }, error = function(e) {
            message("    ", names(devs)[d], " failed: ", conditionMessage(e))
            FALSE
          })
          times[i, d] <- if (ok) bench::hires_time() - t0 else NA_real_
          if (!ok) sizes[d] <- NA_real_
        }
      }
      keep <- !is.na(sizes)
      if (!any(keep)) next
      devs <- devs[keep]
      sizes <- sizes[keep]
      times <- times[, keep, drop = FALSE]
      results[[length(results) + 1]] <- data.frame(
        group = group_name,
        device = rep(names(devs), each = iterations),
        plot = plot_name,
        time = as.vector(times),
        file_size = rep(unname(sizes), each = iterations),
        stringsAsFactors = FALSE
      )
    }
  }
  out <- do.call(rbind, results)
  rownames(out) <- NULL

  pkgs <- c("unigd", "bench", "svglite", "ragg", "Cairo", "ggplot2")
  attr(out, "sysinfo") <- list(
    R.version = R.version.string,
    os = utils::osVersion,
    cpu = cpu_name(),
    cairo = grDevices::grSoftVersion()[["cairo"]],
    packages = vapply(pkgs, function(p) {
      tryCatch(as.character(utils::packageVersion(p)),
               error = function(e) NA_character_)
    }, character(1)),
    timestamp = Sys.time()
  )
  out
}

cpu_name <- function() {
  tryCatch({
    sysname <- Sys.info()[["sysname"]]
    if (sysname == "Windows") {
      suppressWarnings(utils::readRegistry("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                          "HLM"))$ProcessorNameString
    } else if (sysname == "Darwin") {
      system("sysctl -n machdep.cpu.brand_string", intern = TRUE)
    } else {
      mn <- grep("^model name", readLines("/proc/cpuinfo"), value = TRUE)[1]
      sub("^model name\\s*:\\s*", "", mn)
    }
  }, error = function(e) NA_character_)
}

save_example_plots <- function(out_dir) {
  plots <- bench_plots()
  for (name in names(plots)) {
    f <- file.path(out_dir, paste0("bench_plot_", name, ".png"))
    unigd::ugd(width = 360, height = 288)
    plots[[name]]()
    unigd::ugd_save(file = f, as = "png")
    dev.off()
  }
  invisible(names(plots))
}

# One chart per format: median time per device, one panel per plot, with
# unigd highlighted.
save_benchmark_charts <- function(results, out_dir) {
  stopifnot(requireNamespace("ggplot2", quietly = TRUE))
  cols <- c(unigd = "#257de0", other = "#a6a6a6")
  theme <- ggplot2::theme_minimal(base_size = 11) +
    ggplot2::theme(
      strip.text = ggplot2::element_text(face = "bold", hjust = 0),
      panel.grid.major.y = ggplot2::element_blank(),
      panel.grid.minor = ggplot2::element_blank(),
      panel.spacing.x = ggplot2::unit(1.5, "lines")
    )

  med <- aggregate(time ~ group + device + plot, data = results, FUN = median)
  med$ms <- med$time * 1000
  med$kind <- ifelse(med$device == "unigd", "unigd", "other")
  for (grp in unique(results$group)) {
    df <- med[med$group == grp, ]
    lev <- unique(results$device[results$group == grp])
    df$device <- factor(df$device, levels = rev(lev))
    df$plot <- factor(df$plot, levels = unique(results$plot))
    p <- ggplot2::ggplot(df, ggplot2::aes(ms, device, fill = kind)) +
      ggplot2::geom_col(width = 0.7) +
      ggplot2::scale_fill_manual(values = cols, guide = "none") +
      ggplot2::scale_x_continuous(expand = ggplot2::expansion(mult = c(0, 0.08))) +
      ggplot2::facet_wrap(~plot, scales = "free_x", ncol = 3) +
      ggplot2::labs(title = paste(grp, "output, median time"),
                    x = "Time (ms)", y = NULL) +
      theme
    ggplot2::ggsave(file.path(out_dir, paste0("bench_chart_", tolower(grp), ".png")),
                    p, width = 8, height = 1.2 + 0.45 * length(lev) * 2,
                    dpi = 96, bg = "white")
  }
  invisible(NULL)
}
