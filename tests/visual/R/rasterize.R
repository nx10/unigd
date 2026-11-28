# Rasterizers: turn renderer output into PNG files comparable to the
# reference. Each returns list(file, note) or stops on failure.

# Seconds an external tool (Ghostscript, LaTeX, one Chrome call) may take.
tool_timeout <- 60

find_tool <- function(names, env = NULL) {
  if (!is.null(env) && nzchar(Sys.getenv(env))) return(Sys.getenv(env))
  for (n in names) {
    p <- Sys.which(n)
    if (nzchar(p)) return(unname(p))
  }
  ""
}

tools_available <- function() {
  list(
    gs = find_tool(c("gs", "gswin64c", "gswin32c"), "UNIGD_VISUAL_GS"),
    latex = find_tool(c("lualatex", "pdflatex"), "UNIGD_VISUAL_LATEX"),
    rsvg = requireNamespace("rsvg", quietly = TRUE),
    chrome = requireNamespace("chromote", quietly = TRUE) &&
      !identical(Sys.getenv("UNIGD_VISUAL_NO_CHROME"), "true") &&
      tryCatch(nzchar(chromote::find_chrome()), error = function(e) FALSE)
  )
}

read_svg_text <- function(f) {
  if (grepl("\\.svgz$", f)) {
    con <- gzfile(f, "rb")
    on.exit(close(con))
    rawToChar(readBin(con, "raw", 1e8))
  } else {
    rawToChar(readBin(f, "raw", file.size(f)))
  }
}

rasterize_rsvg <- function(f, out, w, h) {
  svg <- charToRaw(read_svg_text(f))
  rsvg::rsvg_png(svg, out, width = w, height = h)
  list(file = out, note = "")
}

rasterize_passthrough <- function(f, out) {
  file.copy(f, out, overwrite = TRUE)
  list(file = out, note = "")
}

rasterize_base64 <- function(f, out) {
  txt <- readLines(f, warn = FALSE)
  txt <- sub("^data:image/png;base64,", "", paste(txt, collapse = ""))
  writeBin(jsonlite::base64_dec(txt), out)
  list(file = out, note = "")
}

# unigd writes premultiplied (associated) alpha; readTIFF returns it as is.
rasterize_tiff <- function(f, out) {
  img <- tiff::readTIFF(f)
  if (length(dim(img)) == 3 && dim(img)[3] == 4) {
    a <- img[, , 4]
    for (k in 1:3) img[, , k] <- ifelse(a > 0, pmin(1, img[, , k] / a), 0)
  }
  png::writePNG(img, out)
  list(file = out, note = "")
}

# `media` = c(w, h) in points pins the page size (PS/EPS carry no reliable
# page size; EPS bounding boxes are cropped to the ink).
run_gs <- function(gs, f, out, dpi, media = NULL) {
  args <- c("-q", "-dSAFER", "-dBATCH", "-dNOPAUSE", "-sDEVICE=pngalpha",
            sprintf("-r%d", round(dpi)), "-dTextAlphaBits=4",
            "-dGraphicsAlphaBits=4",
            if (!is.null(media)) {
              c(sprintf("-dDEVICEWIDTHPOINTS=%g", media[1]),
                sprintf("-dDEVICEHEIGHTPOINTS=%g", media[2]), "-dFIXEDMEDIA")
            },
            paste0("-sOutputFile=", out),
            # no fill adjust: Ghostscript widens hairlines to whole pixels
            # by default, which no other rasterizer here does
            "-c", shQuote("0 0 .setfilladjust2"), "-f", shQuote(f))
  log <- suppressWarnings(system2(gs, args, stdout = TRUE, stderr = TRUE,
                                  timeout = tool_timeout))
  if (identical(attr(log, "status"), 124L)) stop("ghostscript timed out")
  if (!file.exists(out)) {
    stop("ghostscript failed: ", paste(utils::tail(log, 3), collapse = " "))
  }
  list(file = out, note = "")
}

rasterize_pdf <- function(f, out, dpi, tools) {
  if (nzchar(tools$gs)) return(run_gs(tools$gs, f, out, dpi))
  if (!requireNamespace("pdftools", quietly = TRUE)) stop("no PDF rasterizer")
  bm <- pdftools::pdf_render_page(f, dpi = dpi, numeric = TRUE)
  png::writePNG(bm, out)
  list(file = out, note = "pdftools")
}

# Wrap the tikzpicture into a standalone document, compile, rasterize.
rasterize_tikz <- function(f, out, w, h, dpi, tools) {
  tikz <- paste(readLines(f, warn = FALSE, encoding = "UTF-8"), collapse = "\n")
  # pin the page to the device size even with a transparent background
  tikz <- sub("(\\\\begin\\{tikzpicture\\}[^\n]*\n)",
              sprintf("\\1\\\\useasboundingbox (0,0) rectangle (%.2f,%.2f);\n", w, h),
              tikz)
  lua <- grepl("lualatex", basename(tools$latex))
  pre <- if (lua) {
    "\\usepackage{fontspec}"
  } else {
    "\\usepackage[utf8]{inputenc}\\usepackage[T1]{fontenc}\\usepackage{lmodern}"
  }
  doc <- c("\\documentclass[tikz,border=0pt]{standalone}", pre,
           "\\begin{document}", tikz, "\\end{document}")
  wd <- tempfile("tikz")
  dir.create(wd)
  on.exit(unlink(wd, recursive = TRUE))
  writeLines(enc2utf8(doc), file.path(wd, "doc.tex"), useBytes = TRUE)
  old <- setwd(wd)
  on.exit(setwd(old), add = TRUE, after = FALSE)
  res <- suppressWarnings(system2(tools$latex, c("-interaction=nonstopmode", "doc.tex"),
                                  stdout = TRUE, stderr = TRUE, timeout = tool_timeout))
  if (identical(attr(res, "status"), 124L)) stop("LaTeX timed out")
  log <- if (file.exists("doc.log")) readLines("doc.log", warn = FALSE) else ""
  errs <- grep("^! ", log, value = TRUE)
  if (!file.exists("doc.pdf")) {
    stop("LaTeX produced no PDF: ", paste(utils::head(errs, 2), collapse = " "))
  }
  run_gs(tools$gs, file.path(wd, "doc.pdf"), out, dpi)
  note <- if (length(errs)) {
    sprintf("%d LaTeX error(s): %s", length(errs), errs[1])
  } else {
    ""
  }
  list(file = out, note = note)
}

# Headless Chrome: SVG shown through <img>, as in httpgd's web client.
chrome_new <- function() {
  # parallel workers start Chrome at the same time; the default 10 s can be
  # too short on small CI machines
  options(chromote.timeout = max(60, getOption("chromote.timeout", 0)))
  b <- tryCatch(chromote::ChromoteSession$new(),
                error = function(e) chromote::ChromoteSession$new())
  b$Emulation$setDefaultBackgroundColorOverride(
    color = list(r = 0, g = 0, b = 0, a = 0))
  b
}

rasterize_chrome <- function(b, f, out, w, h, scale) {
  html <- paste0(f, ".html")
  src <- utils::URLencode(paste0("file:///", normalizePath(f, winslash = "/")))
  writeLines(sprintf(
    '<!doctype html><html><body style="margin:0;background:transparent"><img src="%s" width="%s" height="%s" style="display:block"></body></html>',
    src, w, h), html)
  b$Emulation$setDeviceMetricsOverride(width = ceiling(w), height = ceiling(h),
                                       deviceScaleFactor = scale, mobile = FALSE)
  url <- utils::URLencode(paste0("file:///", normalizePath(html, winslash = "/")))
  p <- b$Page$loadEventFired(wait_ = FALSE, timeout_ = tool_timeout)
  b$Page$navigate(url, wait_ = FALSE)
  b$wait_for(p)
  shot <- b$Page$captureScreenshot(format = "png", timeout_ = tool_timeout)
  writeBin(jsonlite::base64_dec(shot$data), out)
  unlink(html)
  list(file = out, note = "")
}
