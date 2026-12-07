#!/usr/bin/env Rscript
# Compares two output trees of render.R byte for byte.
#
# Usage: Rscript bench/identity/compare.R <dir_a> <dir_b>
#
# Files that differ are compared again after removing what differs between
# two renders of the same build: the creation date of PS and EPS files, the
# creation date and file ID of PDF files (and the stream lengths and offsets
# they change), and the random ID of the portable SVG renderers. Compressed
# PDF streams are compared inflated. Exits with status 1 if any file differs after that, or exists
# in only one tree.
#
# PS and EPS output of interpolated rasters varies between processes of the
# same build (a Cairo bug:
# https://gitlab.freedesktop.org/cairo/cairo/-/work_items/1003): the size,
# matrix and data of the embedded image. PS and EPS files of the cases in
# `unstable_cases` that differ only in their images are reported as
# "unstable" and do not fail the comparison.

args <- commandArgs(trailingOnly = TRUE)
stopifnot(length(args) == 2)
dir_a <- args[[1]]
dir_b <- args[[2]]

read_raw <- function(f) readBin(f, "raw", file.size(f))

# Byte string as a character string for matching (NUL bytes would end it
# early). Only match positions are taken from it: they are byte offsets.
as_chr <- function(x) rawToChar(replace(x, x == as.raw(0), as.raw(1)))

# Replaces the matches of `pattern` in the bytes `x`. Bytes outside the
# matches are kept exactly.
sub_raw <- function(x, pattern, replacement) {
  m <- gregexpr(pattern, as_chr(x), perl = TRUE, useBytes = TRUE)[[1]]
  if (m[1] < 0) return(x)
  len <- attr(m, "match.length")
  parts <- list()
  pos <- 1
  for (k in seq_along(m)) {
    a <- m[k]
    e <- a + len[k] - 1
    if (a > pos) parts[[length(parts) + 1]] <- x[pos:(a - 1)]
    hit <- as_chr(x[a:e])
    parts[[length(parts) + 1]] <-
      charToRaw(sub(pattern, replacement, hit, perl = TRUE, useBytes = TRUE))
    pos <- e + 1
  }
  if (pos <= length(x)) parts[[length(parts) + 1]] <- x[pos:length(x)]
  do.call(c, parts)
}

# Inflates the Flate streams of a PDF in place.
inflate_pdf <- function(x) {
  s <- as_chr(x)
  starts <- gregexpr("(?<!end)stream\r?\n", s, perl = TRUE, useBytes = TRUE)[[1]]
  if (starts[1] < 0) return(x)
  # Cairo ends a stream with "\n" (a "\r" before it is data).
  ends <- gregexpr("\nendstream", s, perl = TRUE, useBytes = TRUE)[[1]]
  parts <- list()
  pos <- 1
  for (k in seq_along(starts)) {
    a <- starts[k] + attr(starts, "match.length")[k]
    e <- ends[ends >= a][1] - 1
    if (is.na(e)) break
    parts[[length(parts) + 1]] <- x[pos:(a - 1)]
    body <- if (e >= a) x[a:e] else raw()
    inflated <- tryCatch(memDecompress(body, type = "gzip"), error = function(err) NULL)
    parts[[length(parts) + 1]] <- if (is.null(inflated)) body else inflated
    pos <- e + 1
  }
  parts[[length(parts) + 1]] <- x[pos:length(x)]
  do.call(c, parts)
}

# Random suffix of the portable SVG IDs: 12 hex digits (a UUID in earlier versions)
unique_id <- "([a-z0-9]-)[0-9a-f]{8}([0-9a-f]{4}|-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})(?![0-9a-f])"

normalize <- function(x, renderer) {
  switch(renderer,
    ps = ,
    eps = sub_raw(x, "%%CreationDate:[^\n]*", "%%CreationDate:"),
    pdf = {
      y <- inflate_pdf(x)
      y <- sub_raw(y, "/(CreationDate|ModDate) *\\(D:[^)]*\\)", "/\\1 ()")
      y <- sub_raw(y, "/ID *\\[ *<[0-9A-Fa-f]*> *<[0-9A-Fa-f]*> *\\]", "/ID []")
      # The date changes the size of the compressed stream that holds it, so
      # stream lengths and offsets (xref stream, startxref) differ too.
      y <- sub_raw(y, "(?s)(/Type /XRef.*?stream\r?\n).*?(\nendstream)", "\\1\\2")
      y <- sub_raw(y, "(\\d+ 0 obj\\s+)\\d+(\\s+endobj)", "\\1\\2")
      y <- sub_raw(y, "/Length \\d+", "/Length")
      sub_raw(y, "startxref\\s+\\d+", "startxref")
    },
    svgp = sub_raw(x, unique_id, "\\1ID"),
    svgzp = sub_raw(memDecompress(x, type = "gzip"), unique_id, "\\1ID"),
    x
  )
}

unstable_cases <- c("visual_raster_interpolate", "visual_test_pattern",
                    "ggplot_tile_text", "base_raster_mix")

# Cairo's PS images: the matrix before the image, its dictionary and its data.
blank_images <- function(x) {
  sub_raw(x, "(?s)(\\[[^]\\n]*\\] concat\\n)?/cairo_ascii85_file currentfile.*?~>",
          "IMAGE")
}

# Normalized a and b of file f differ only in their images.
is_unstable <- function(f, renderer, a, b) {
  !grepl("\\.err$", f) && renderer %in% c("ps", "eps") &&
    sub("/.*$", "", f) %in% unstable_cases &&
    identical(blank_images(normalize(a, renderer)), blank_images(normalize(b, renderer)))
}

files_a <- list.files(dir_a, recursive = TRUE)
files_b <- list.files(dir_b, recursive = TRUE)
only_a <- setdiff(files_a, files_b)
only_b <- setdiff(files_b, files_a)
common <- intersect(files_a, files_b)

status <- character(length(common))
for (i in seq_along(common)) {
  f <- common[[i]]
  a <- read_raw(file.path(dir_a, f))
  b <- read_raw(file.path(dir_b, f))
  if (identical(a, b)) {
    status[i] <- "identical"
    next
  }
  renderer <- sub("\\.err$", "", sub("^.*?\\.", "", basename(f)))
  same <- tryCatch(identical(normalize(a, renderer), normalize(b, renderer)),
                   error = function(e) FALSE)
  unstable <- !same && tryCatch(is_unstable(f, renderer, a, b), error = function(e) FALSE)
  status[i] <- if (same) "normalized" else if (unstable) "unstable" else "DIFFERENT"
}

renderer_of <- sub("\\.err$", "", sub("^.*?\\.", "", basename(common)))
tab <- table(renderer_of, status)
print(tab)
cat(sprintf("\n%d files: %d identical, %d identical after normalization, %d unstable (known), %d different\n",
            length(common), sum(status == "identical"), sum(status == "normalized"),
            sum(status == "unstable"), sum(status == "DIFFERENT")))
if (length(only_a)) cat("Only in", dir_a, ":\n", paste0("  ", only_a, "\n"))
if (length(only_b)) cat("Only in", dir_b, ":\n", paste0("  ", only_b, "\n"))
if (any(status == "unstable")) {
  cat("Unstable (Cairo PS/EPS images only, not a failure):\n",
      paste0("  ", common[status == "unstable"], "\n"))
}
if (any(status == "DIFFERENT")) {
  cat("Different:\n", paste0("  ", common[status == "DIFFERENT"], "\n"))
}
quit(status = if (any(status == "DIFFERENT") || length(only_a) || length(only_b)) 1 else 0)
