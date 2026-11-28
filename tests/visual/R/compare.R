# Tolerant image comparison.
#
# Both images are premultiplied RGBA, box blurred (radius = scale px) to
# absorb anti-aliasing and sub-pixel glyph placement, then compared per pixel
# by the largest channel difference. The score is the percentage of pixels
# whose blurred difference exceeds `pixel_tol`. `blob` counts pixels at the
# center of a solid (4 * scale + 1)^2 block of differing pixels: small but
# real defects (a wrong corner, a missing glyph) have one, anti-aliasing noise
# does not.

read_rgba <- function(f) {
  a <- png::readPNG(f)
  if (length(dim(a)) == 2) a <- array(a, c(dim(a), 1))
  d <- dim(a)
  out <- array(1, c(d[1], d[2], 4))
  if (d[3] <= 2) {
    for (k in 1:3) out[, , k] <- a[, , 1]
    if (d[3] == 2) out[, , 4] <- a[, , 2]
  } else {
    out[, , 1:3] <- a[, , 1:3]
    if (d[3] == 4) out[, , 4] <- a[, , 4]
  }
  out
}

resize_nearest <- function(a, h, w) {
  d <- dim(a)
  if (d[1] == h && d[2] == w) return(a)
  ri <- pmin(d[1], floor((seq_len(h) - 0.5) * d[1] / h) + 1)
  ci <- pmin(d[2], floor((seq_len(w) - 0.5) * d[2] / w) + 1)
  a[ri, ci, , drop = FALSE]
}

premultiply <- function(a) {
  for (k in 1:3) a[, , k] <- a[, , k] * a[, , 4]
  a
}

blur_cols <- function(m, r) {
  n <- nrow(m)
  cs <- rbind(0, apply(m, 2, cumsum))
  i <- seq_len(n)
  lo <- pmax(i - r, 1)
  hi <- pmin(i + r, n)
  (cs[hi + 1, , drop = FALSE] - cs[lo, , drop = FALSE]) / (hi - lo + 1)
}

box_blur <- function(m, r) {
  if (r < 1) return(m)
  t(blur_cols(t(blur_cols(m, r)), r))
}

# Composite over white, for formats without an alpha channel.
flatten_white <- function(a) {
  for (k in 1:3) a[, , k] <- a[, , k] * a[, , 4] + (1 - a[, , 4])
  a[, , 4] <- 1
  a
}

compare_images <- function(ref_file, out_file, diff_file, scale, pixel_tol = 0.2,
                           flatten = FALSE) {
  ref <- read_rgba(ref_file)
  out <- read_rgba(out_file)
  if (flatten) {
    ref <- flatten_white(ref)
    out <- flatten_white(out)
  }
  h <- dim(ref)[1]
  w <- dim(ref)[2]
  size_note <- if (!identical(dim(out)[1:2], dim(ref)[1:2])) {
    sprintf("size %dx%d resized to %dx%d", dim(out)[2], dim(out)[1], w, h)
  } else {
    ""
  }
  out <- resize_nearest(out, h, w)
  pr <- premultiply(ref)
  po <- premultiply(out)
  d <- matrix(0, h, w)
  for (k in 1:4) {
    d <- pmax(d, abs(box_blur(pr[, , k], scale) - box_blur(po[, , k], scale)))
  }
  bad <- d > pixel_tol
  blob <- sum(box_blur(bad * 1, 2 * scale) > 0.999)
  write_diff(ref, d, bad, diff_file)
  list(score = 100 * mean(bad), mean = 100 * mean(d), blob = blob, note = size_note)
}

# Faded grey reference with differing pixels in red.
write_diff <- function(ref, d, bad, file) {
  grey <- (0.3 * ref[, , 1] + 0.59 * ref[, , 2] + 0.11 * ref[, , 3]) * ref[, , 4] +
    (1 - ref[, , 4])
  base <- 0.75 + 0.25 * grey
  intensity <- pmin(1, d * 3)
  img <- array(0, c(dim(d), 3))
  img[, , 1] <- ifelse(bad, 1, base * (1 - intensity) + intensity)
  img[, , 2] <- ifelse(bad, 0, base * (1 - intensity))
  img[, , 3] <- ifelse(bad, 0, base * (1 - intensity))
  png::writePNG(img, file)
}
