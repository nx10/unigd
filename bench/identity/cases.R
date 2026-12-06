# Cases for the output identity check (see render.R).
#
# identity_cases() returns a list of list(name, width, height, bg, args, draw,
# replay). `draw()` draws one or more pages on the current device, opened with
# ugd(width, height, bg) and the extra arguments `args`. `replay` (optional)
# is a function(case) run after the first renders, for cases that exercise
# replays; it renders through out() itself. Building the list is cheap: data
# is made in draw().

identity_cases <- function(repo) {
  cases <- list()
  add <- function(name, draw, width = 400, height = 300, bg = "white", replay = NULL,
                  args = list()) {
    cases[[length(cases) + 1]] <<- list(name = name, draw = draw, width = width,
                                        height = height, bg = bg, args = args,
                                        replay = replay)
  }

  # Visual suite.
  env <- new.env()
  sys.source(file.path(repo, "tests", "visual", "R", "test_pattern.R"), envir = env)
  sys.source(file.path(repo, "tests", "visual", "cases.R"), envir = env)
  for (vc in env$visual_cases) {
    add(paste0("visual_", vc$name), vc$draw, vc$width, vc$height, vc$bg)
  }

  # Large cases, at sizes that span many chunks.
  penv <- new.env()
  sys.source(file.path(repo, "bench", "identity", "large_cases.R"), envir = penv)
  for (case in penv$CASES) {
    for (n in c(1e3, 1e5)) {
      if (case == "ggplot_point" && n > 1e4) next
      add(sprintf("profiling_%s_%g", case, n), local({
        case <- case
        n <- n
        function() penv$make_case(case, n)$draw()
      }), 720, 576)
    }
  }

  set.seed(1)
  # Base graphics.
  add("base_iris_pairs", function() pairs(iris[1:4], col = iris$Species))
  add("base_percol", function() {
    n <- 5000
    plot(runif(n), runif(n), col = hcl.colors(n), pch = 19, cex = 0.5)
  })
  add("base_heatmap", function() image(matrix(runif(60 * 40), 60, 40), useRaster = FALSE))
  add("base_heatmap_raster", function() image(matrix(runif(60 * 40), 60, 40), useRaster = TRUE))
  add("base_matplot", function() {
    m <- apply(matrix(rnorm(50 * 40), 50), 2, cumsum)
    matplot(m, type = "l", lty = 1:6, col = 1:8)
  })
  add("base_symbols", function() {
    symbols(runif(30), runif(30), circles = runif(30), inches = 0.3, bg = "tomato",
            fg = "navy")
    symbols(runif(10), runif(10), squares = runif(10), inches = 0.2, add = TRUE, lwd = 3)
  })
  add("base_lines_styles", function() {
    plot.new()
    plot.window(c(0, 1), c(0, 12))
    for (i in 0:11) {
      lines(c(0.1, 0.5, 0.9), c(i, i + 0.6, i), lwd = c(0, 0.5, 1, 2, 4, 8)[i %% 6 + 1],
            lty = i %% 7, lend = c("round", "butt", "square")[i %% 3 + 1],
            ljoin = c("round", "mitre", "bevel")[i %% 3 + 1],
            lmitre = c(1, 10, 3)[i %% 3 + 1], col = c(NA, rgb(1, 0, 0, 0.5), "blue")[i %% 3 + 1])
    }
  })
  add("base_alternating_ops", function() {
    # One point per graphics operation, alternating style: the device buffer is
    # spliced into the page once per operation.
    plot(0:1, 0:1, type = "n")
    for (i in 1:300) {
      points(runif(1), runif(1), col = c("red", "blue", "red")[i %% 3 + 1],
             pch = c(1, 19, 15)[i %% 3 + 1], cex = c(1, 1, 2)[i %% 2 + 1])
    }
    for (i in 1:50) {
      text(runif(1), runif(1), paste("t", i), font = i %% 4 + 1, cex = 0.5 + (i %% 3) / 2,
           family = c("sans", "serif", "mono")[i %% 3 + 1], srt = i * 7)
    }
    for (i in 1:50) rect(runif(1), runif(1), runif(1), runif(1), col = NA, border = i)
  })
  add("base_negative_zero", function() {
    plot.new()
    segments(0.1, 0.1, 0.9, 0.9, lwd = -0)
    segments(0.1, 0.9, 0.9, 0.1, lwd = 0)
    segments(0.1, 0.5, 0.9, 0.5, lwd = NA)
    rect(0.2, 0.2, 0.4, 0.4, col = NA, border = NA)
    points(0.5, 0.5, cex = 0)
  })
  add("base_large_records", function() {
    plot.new()
    t <- seq(0, 2 * pi, length.out = 6000)
    polygon(0.5 + 0.4 * cos(t), 0.5 + 0.4 * sin(3 * t), col = "#33669980")
    lines(seq(0, 1, length.out = 9000), 0.5 + 0.3 * sin(seq(0, 60, length.out = 9000)))
    rasterImage(as.raster(matrix(hcl.colors(250 * 200), 200)), 0.1, 0.1, 0.4, 0.4,
                interpolate = FALSE)
    text(0.5, 0.05, strrep("long text ", 7000), cex = 0.1)
  })
  add("base_many_clips", function() {
    par(mfrow = c(4, 4), mar = c(1, 1, 1, 1))
    for (i in 1:16) plot(cumsum(rnorm(40)), type = "o", col = i, pch = i)
  })
  add("base_xpd_clip_changes", function() {
    plot(1:10)
    for (i in 1:40) {
      par(xpd = i %% 2 == 0)
      points(i / 3, 11, pch = 19, col = i)
      clip(0, i / 4, 0, 10)
      abline(h = i / 4, col = "grey")
    }
  })
  add("base_paths", function() {
    plot.new()
    sq <- function(cx, cy, r) list(x = cx + c(-r, r, r, -r), y = cy + c(-r, -r, r, r))
    a <- sq(0.25, 0.5, 0.2)
    b <- sq(0.25, 0.5, 0.1)
    polypath(c(a$x, NA, b$x), c(a$y, NA, b$y), col = "orange", rule = "winding")
    a <- sq(0.75, 0.5, 0.2)
    b <- sq(0.75, 0.5, 0.1)
    polypath(c(a$x, NA, rev(b$x)), c(a$y, NA, rev(b$y)), col = "purple", rule = "evenodd",
             lty = 2, lwd = 3)
  })
  add("base_plotmath", function() {
    plot.new()
    text(0.5, 0.8, expression(hat(beta) == (X^t * X)^{-1} * X^t * y), cex = 1.5)
    text(0.5, 0.5, expression(sum(x[i], i == 1, n) / sqrt(alpha^2 + beta^2)))
    text(0.5, 0.2, expression(integral(f(x) * dx, a, b) %~~% bar(x)), srt = 15)
  })
  add("text_fallback_fonts", function() {
    plot.new()
    text(0.5, 0.8, "Latin 日本語 mixed नमस्ते")
    text(0.5, 0.6, "مرحبا and 你好", srt = 30, adj = 0)
    text(0.5, 0.4, "emoji \U0001F600 ☃ αβγ", adj = 1)
    text(0.5, 0.2, "一二三", family = "serif", font = 2)
  })
  add("base_raster_mix", function() {
    plot.new()
    m <- matrix(c("red", "#00FF0080", "blue", NA), 2)
    rasterImage(as.raster(m), 0, 0, 0.5, 0.5, interpolate = FALSE)
    rasterImage(as.raster(m), 0.5, 0.5, 1, 1, interpolate = TRUE, angle = 20)
  })

  # Grid.
  add("grid_viewports", function() {
    grid::grid.newpage()
    for (i in 1:6) {
      grid::pushViewport(grid::viewport(x = i / 7, width = 0.12, height = 0.8, clip = "on",
                                        angle = 0))
      grid::grid.rect(gp = grid::gpar(fill = i, col = NA))
      grid::grid.circle(r = 0.3 + i / 10, gp = grid::gpar(fill = NA, lwd = i))
      grid::grid.text(paste("vp", i), rot = 90 * (i %% 2))
      grid::popViewport()
    }
  })
  add("grid_path_rules", function() {
    grid::grid.newpage()
    x <- c(0.1, 0.4, 0.4, 0.1, 0.2, 0.3, 0.3, 0.2)
    y <- c(0.1, 0.1, 0.4, 0.4, 0.2, 0.2, 0.3, 0.3)
    grid::grid.path(x, y, id = rep(1:2, each = 4), rule = "winding",
                    gp = grid::gpar(fill = "grey"))
    grid::grid.path(x + 0.5, y, id = rep(1:2, each = 4), rule = "evenodd",
                    gp = grid::gpar(fill = "grey"))
    grid::grid.raster(matrix(c(0, 1, 1, 0), 2), x = 0.5, y = 0.75, width = 0.3,
                      interpolate = FALSE)
  })

  # ggplot2.
  if (requireNamespace("ggplot2", quietly = TRUE)) {
    gg <- function(p) function() print(p)
    df <- data.frame(x = rnorm(2000), y = rnorm(2000), g = sample(letters[1:5], 2000, TRUE))
    add("ggplot_groups", gg(ggplot2::ggplot(df, ggplot2::aes(x, y, colour = g)) +
                              ggplot2::geom_point(size = 0.8)), 600, 400)
    add("ggplot_facets", gg(ggplot2::ggplot(df, ggplot2::aes(x, y)) +
                              ggplot2::geom_point(alpha = 0.3) +
                              ggplot2::geom_smooth(method = "lm", formula = y ~ x) +
                              ggplot2::facet_wrap(~g)), 600, 400)
    add("ggplot_tile_text", gg(ggplot2::ggplot(expand.grid(a = 1:20, b = 1:15),
                                               ggplot2::aes(a, b, fill = a * b)) +
                                 ggplot2::geom_tile() +
                                 ggplot2::geom_text(ggplot2::aes(label = a * b), size = 2) +
                                 ggplot2::theme_minimal()), 600, 400)
    add("ggplot_polygons", gg(ggplot2::ggplot(data.frame(
      x = c(0, 1, 1, 0, 2, 3, 2.5), y = c(0, 0, 1, 1, 0, 0, 1), id = c(1, 1, 1, 1, 2, 2, 2)),
      ggplot2::aes(x, y, group = id, fill = factor(id))) +
      ggplot2::geom_polygon(colour = "black", linewidth = 1) +
      ggplot2::geom_path(colour = "red", linetype = 2)), 500, 300)
  }

  # Web fonts: the CSS goes to the svg and svgz style block.
  web_text <- function() {
    plot(1:10, main = "Web fonts", xlab = "x label", ylab = "y label")
    text(5, 5, "family", family = "serif", font = 3)
  }
  add("web_fonts_url", web_text, args = list(web_fonts = "https://fonts.example.com/a.css"))
  add("web_fonts_rules", web_text, args = list(web_fonts = list(
    "@import url(\"https://fonts.example.com/b.css\");",
    "@font-face { font-family: 'X ]]> Y'; src: url(data:font/woff2;base64,AAAA); }")))

  # Replays: a resize, an R error during the replay, an error inside a
  # graphics call, and a jump out of the replay (as an interrupt).
  add("replay_resize", function() plot(1:20, main = "resize"),
      replay = function(case) out("resized", width = case$width + 37, height = case$height + 23))
  add("replay_older_page", function() {
    plot(1:5, main = "first")
    plot(5:1, main = "second")
  }, replay = function(case) out("older", page = 1, width = case$width + 10))
  add("replay_error", function() {
    plot(1:10)
    st <- new.env()
    st$armed <- FALSE
    grDevices::recordGraphics(if (st$armed) stop("replay boom"), list(st = st), globalenv())
    st$armed <- TRUE
    assign("identity_st", st, globalenv())
  }, replay = function(case) {
    suppressWarnings(out("failed", width = case$width + 20))
    identity_st$armed <- FALSE
    points(5, 5, pch = 19)
    out("after")
  })
  add("replay_error_in_call", function() {
    plot.new()
    st <- new.env()
    st$armed <- FALSE
    grDevices::recordGraphics(
      if (st$armed) {
        grid::grid.rect(x = c(0.25, 0.75), width = 0.1, height = 0.1,
                        gp = grid::gpar(fill = c("#FF0000", "nosuchcolour")))
      },
      list(st = st), globalenv())
    st$armed <- TRUE
    assign("identity_st", st, globalenv())
  }, replay = function(case) {
    suppressWarnings(out("failed", width = case$width + 20))
    identity_st$armed <- FALSE
    points(0.5, 0.5)
    out("after")
  })
  add("replay_interrupted", function() {
    plot.new()
    text(0.5, 0.5, "interrupt_probe")
    st <- new.env()
    st$jump <- FALSE
    grDevices::recordGraphics(if (st$jump) invokeRestart("identity_jump"), list(st = st),
                              globalenv())
    st$jump <- TRUE
    assign("identity_st", st, globalenv())
  }, replay = function(case) {
    withRestarts(ugd_render(width = case$width + 20, height = case$height),
                 identity_jump = function() NULL)
    identity_st$jump <- FALSE
    out("after", width = case$width + 20)
  })

  cases
}
