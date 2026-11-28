#!/usr/bin/env Rscript
# Turn stages.csv / probe.csv / browser.csv into markdown tables (medians).
#
# Usage: Rscript bench/profiling/summarize.R <results_dir> [probe_dir] [browser_dir]
# Writes <results_dir>/summary.md and prints it.

args <- commandArgs(trailingOnly = TRUE)
res_dir <- args[[1]]
probe_dir <- if (length(args) >= 2) args[[2]] else res_dir
browser_dir <- if (length(args) >= 3) args[[3]] else res_dir

out <- character()
say <- function(...) out <<- c(out, paste0(...))
fmt_s <- function(x) ifelse(is.na(x), "", ifelse(x < 0.01, sprintf("%.2f ms", x * 1e3),
                     ifelse(x < 1, sprintf("%.0f ms", x * 1e3), sprintf("%.2f s", x))))
fmt_b <- function(x) ifelse(is.na(x), "", ifelse(x < 2^20, sprintf("%.0f KB", x / 2^10),
                     sprintf("%.1f MB", x / 2^20)))
fmt_ms <- function(x) ifelse(is.na(x), "", sprintf("%.0f", x))
md_table <- function(df) {
  say("| ", paste(names(df), collapse = " | "), " |")
  say("|", paste(rep("---", ncol(df)), collapse = "|"), "|")
  for (i in seq_len(nrow(df))) say("| ", paste(unlist(df[i, ]), collapse = " | "), " |")
  say("")
}

st <- read.csv(file.path(res_dir, "stages.csv"), stringsAsFactors = FALSE)
med <- function(stage, variant, col = "seconds") {
  d <- st[st$stage == stage & st$variant == variant, ]
  if (!nrow(d)) return(function(case, n) NA)
  a <- aggregate(d[[col]], list(case = d$case, n = d$n), median, na.rm = TRUE)
  function(case, n) {
    v <- a$x[a$case == case & a$n == n]
    if (length(v)) v else NA
  }
}
memv <- function(variant) {
  d <- st[st$stage == "memory" & st$variant == variant, ]
  function(case, n) {
    v <- d$value[d$case == case & d$n == n]
    if (length(v)) v[1] else NA
  }
}
keys <- unique(st[, c("case", "n")])
keys <- keys[order(match(keys$case, unique(st$case)), keys$n), ]
kv <- function(f) mapply(f, keys$case, keys$n)

# --- Stage 1/2 ---
eng <- kv(med("engine", "void_dev"))
frame <- kv(med("engine", "void_frame_only"))
pdfn <- kv(med("engine", "pdf_null"))
con <- kv(med("construct", "ugd"))
des <- kv(med("destroy", "dev.off"))
ndc <- kv(memv("draw_calls"))
memd <- kv(memv("private_delta"))
say("## Engine baseline and draw-list construction (median seconds)")
say("")
md_table(data.frame(
  case = keys$case, n = format(keys$n, scientific = TRUE),
  `void_dev` = fmt_s(eng), `frame only` = fmt_s(frame), `pdf(NULL)` = fmt_s(pdfn),
  `ugd() construct` = fmt_s(con), `unigd share` = fmt_s(con - eng),
  `dev.off()` = fmt_s(des), `draw calls` = format(ndc, big.mark = ","),
  `mem delta` = fmt_b(memd), `B/call` = sprintf("%.0f", memd / ndc),
  check.names = FALSE))

# --- Stage 3 ---
say("## Rendering an existing page, per renderer (median seconds / output size)")
say("")
variants <- function(stage) unique(st$variant[st$stage == stage])
rens <- variants("render")
cols <- list(case = keys$case, n = format(keys$n, scientific = TRUE))
for (r in rens) {
  cols[[r]] <- paste0(fmt_s(kv(med("render", r))), " / ", fmt_b(kv(med("render", r, "bytes"))))
}
if (length(variants("replay"))) {
  cols[["resize replay + svg"]] <- fmt_s(kv(med("replay", "resize+svg")))
}
md_table(as.data.frame(cols, check.names = FALSE))

# --- Stage 4 ---
if (length(variants("save"))) {
  say("## ugd_save() of an existing page (median seconds / file size)")
  say("")
  cols <- list(case = keys$case, n = format(keys$n, scientific = TRUE))
  for (r in variants("save")) {
    cols[[r]] <- paste0(fmt_s(kv(med("save", r))), " / ", fmt_b(kv(med("save", r, "bytes"))))
  }
  md_table(as.data.frame(cols, check.names = FALSE))
}

# --- Stage 5 ---
if (length(variants("e2e"))) {
  say("## End to end, open device + plot + write file + close (median seconds / file size)")
  say("")
  devs <- c("unigd svg", "svglite", "unigd png", "ragg::agg_png", "grDevices::png(cairo)",
            "grDevices::pdf")
  cols <- list(case = keys$case, n = format(keys$n, scientific = TRUE))
  for (d in devs) {
    cols[[d]] <- paste0(fmt_s(kv(med("e2e", d))), " / ", fmt_b(kv(med("e2e", d, "bytes"))))
  }
  md_table(as.data.frame(cols, check.names = FALSE))
}

# --- Probes ---
pf <- file.path(probe_dir, "probe.csv")
if (file.exists(pf)) {
  pr <- read.csv(pf, stringsAsFactors = FALSE)
  pr$n[is.na(pr$n)] <- 0
  pa <- aggregate(value ~ case + n + probe + metric, pr, median, na.action = na.pass)
  pv <- function(case, n, probe, metric) {
    v <- pa$value[pa$case == case & pa$n %in% n & pa$probe == probe & pa$metric == metric]
    if (length(v)) v[1] else NA
  }
  sz <- pa[pa$probe == "sizeof" & !grepl("^heap_", pa$metric), ]
  say("## sizeof / heap footprint per draw call (bytes)")
  say("")
  md_table(data.frame(type = sz$metric, bytes = sz$value))

  al <- pa[pa$probe == "alloc", ]
  say("## Synthetic: build/destroy n circles, current vs SoA batch")
  say("")
  ns <- sort(unique(al$n))
  md_table(data.frame(
    n = format(ns, scientific = TRUE),
    `current build` = fmt_s(sapply(ns, function(n) pv("synthetic_circles", n, "alloc", "current_build"))),
    `current destroy` = fmt_s(sapply(ns, function(n) pv("synthetic_circles", n, "alloc", "current_destroy"))),
    `SoA build` = fmt_s(sapply(ns, function(n) pv("synthetic_circles", n, "alloc", "soa_build"))),
    `SoA destroy` = fmt_s(sapply(ns, function(n) pv("synthetic_circles", n, "alloc", "soa_destroy"))),
    `SoA bytes` = fmt_b(sapply(ns, function(n) pv("synthetic_circles", n, "alloc", "soa_bytes"))),
    check.names = FALSE))

  pk <- unique(pr[pr$case != "none" & pr$case != "synthetic_circles", c("case", "n")])
  pk <- pk[order(match(pk$case, unique(pk$case)), pk$n), ]
  pkv <- function(probe, metric) mapply(function(c, n) pv(c, n, probe, metric), pk$case, pk$n)

  say("## Render split (C++ render vs copy to R)")
  say("")
  md_table(data.frame(
    case = pk$case, n = format(pk$n, scientific = TRUE),
    `svg render` = fmt_s(pkv("render_split:svg", "render")),
    `svg std::string copy` = fmt_s(pkv("render_split:svg", "copy_std_string")),
    `svg mkChar` = fmt_s(pkv("render_split:svg", "to_R")),
    `json render` = fmt_s(pkv("render_split:json", "render")),
    `json to R` = fmt_s(pkv("render_split:json", "to_R") + pkv("render_split:json", "copy_std_string")),
    `svgz render` = fmt_s(pkv("render_split:svgz", "render")),
    `png render` = fmt_s(pkv("render_split:png", "render")),
    `pdf render` = fmt_s(pkv("render_split:pdf", "render")),
    `visit pass` = fmt_s(pkv("visit", "visit_pass")),
    `flat pass` = fmt_s(pkv("visit", "soa_pass")),
    check.names = FALSE))

  say("## Raster variants on the same page (Cairo image surface, raster only)")
  say("")
  md_table(data.frame(
    case = pk$case, n = format(pk$n, scientific = TRUE),
    current = fmt_s(pkv("cairo_variants", "current")),
    `no AA` = fmt_s(pkv("cairo_variants", "current_noaa")),
    `batched path` = fmt_s(pkv("cairo_variants", "batched")),
    `stamp (cairo_paint)` = fmt_s(pkv("cairo_variants", "stamp")),
    `stamp (C++ blit)` = fmt_s(pkv("cairo_variants", "blit")),
    `PNG encode` = fmt_s(pkv("cairo_variants", "png_encode")),
    check.names = FALSE))

  say("## SVG output variants (time / size)")
  say("")
  md_table(data.frame(
    case = pk$case, n = format(pk$n, scientific = TRUE),
    current = paste0(fmt_s(pkv("svg_variant:current", "seconds")), " / ", fmt_b(pkv("svg_variant:current", "bytes"))),
    grouped = paste0(fmt_s(pkv("svg_variant:grouped", "seconds")), " / ", fmt_b(pkv("svg_variant:grouped", "bytes"))),
    `one path per run` = paste0(fmt_s(pkv("svg_variant:path", "seconds")), " / ", fmt_b(pkv("svg_variant:path", "bytes"))),
    `batch runs` = pkv("svg_variant:path", "runs"),
    check.names = FALSE))

  sw <- pa[pa$probe == "strwidth", ]
  if (nrow(sw)) {
    say("## Text: font resolution and string width per label")
    say("")
    ns <- sort(unique(sw$n))
    md_table(data.frame(
      n = format(ns, scientific = TRUE),
      `resolve_font` = fmt_s(sapply(ns, function(n) pv("text", n, "strwidth", "resolve_font"))),
      `strWidth` = fmt_s(sapply(ns, function(n) pv("text", n, "strwidth", "strWidth"))),
      check.names = FALSE))
  }
}

bf <- file.path(browser_dir, "browser.csv")
if (file.exists(bf)) {
  br <- read.csv(bf, stringsAsFactors = FALSE)
  br <- br[br$metric != "renderer", ]
  br$value <- suppressWarnings(as.numeric(br$value))
  ba <- aggregate(value ~ kind + case + n + variant + metric, br, median)
  bv <- function(kind, case, n, variant, metric) {
    v <- ba$value[ba$kind == kind & ba$case == case & ba$n == n & ba$variant == variant &
                  ba$metric == metric]
    if (length(v)) v[1] else NA
  }
  bk <- unique(br[br$kind == "svg_img", c("case", "n", "variant")])
  bk <- bk[order(bk$case, bk$n, bk$variant), ]
  f <- function(kind, metric) mapply(function(c, n, v) bv(kind, c, n, v, metric),
                                     bk$case, bk$n, bk$variant)
  say("## Browser (headless Chrome), SVG path, median ms")
  say("")
  md_table(data.frame(
    case = bk$case, n = format(bk$n, scientific = TRUE), variant = bk$variant,
    `img load+decode` = fmt_ms(f("svg_img", "load_decode")),
    `img raster` = fmt_ms(f("svg_img", "raster_canvas")),
    `DOM fetch` = fmt_ms(f("svg_dom", "fetch_text")),
    `DOM parse` = fmt_ms(f("svg_dom", "parse_import")),
    `DOM insert+layout` = fmt_ms(f("svg_dom", "insert_layout")),
    `DOM 2 frames` = fmt_ms(f("svg_dom", "two_frames")),
    nodes = f("svg_dom", "nodes"), bytes = fmt_b(f("svg_dom", "bytes")),
    check.names = FALSE))
  ns <- sort(unique(br$n[br$kind == "webgl"]))
  say("## Browser client-side rendering (synthetic points), median ms")
  say("")
  md_table(data.frame(
    n = format(ns, scientific = TRUE),
    `WebGL first frame` = fmt_ms(sapply(ns, function(n) bv("webgl", "synthetic", n, "instanced", "first_frame"))),
    `WebGL redraw` = sprintf("%.1f", sapply(ns, function(n) bv("webgl", "synthetic", n, "instanced", "redraw"))),
    `payload (f32 xy)` = fmt_b(sapply(ns, function(n) bv("webgl", "synthetic", n, "instanced", "payload_bytes"))),
    `Canvas2D arcs` = fmt_ms(sapply(ns, function(n) bv("canvas2d", "synthetic", n, "arc_stroke", "draw"))),
    check.names = FALSE))
}

writeLines(out, file.path(res_dir, "summary.md"))
cat(out, sep = "\n")
