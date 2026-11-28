# Tolerant image comparison.
#
# Both images are premultiplied RGBA. Three measures:
# - score: images box blurred (radius = scale px) to absorb anti-aliasing and
#   sub-pixel placement, then compared per pixel by the largest channel
#   difference; the percentage of pixels differing by more than `pixel_tol`.
# - blob: pixels at the center of a solid (4 * scale + 1)^2 block of differing
#   pixels. Small but real defects (a wrong corner, a missing glyph) have one,
#   anti-aliasing noise does not.
# - sharp: unblurred pixels that lie outside the other image's value range
#   within `scale` px by more than `pixel_tol`. Blurring dilutes a missing
#   hairline below `pixel_tol`; this envelope check does not, while still
#   tolerating features that moved by up to `scale` px.
# Sizes may differ by `size_tol` px (rounding); larger mismatches are
# reported, and the output is resized only to still compute the measures.

size_tol <- 1

# Smallest number of sharp pixels that counts: two blob areas, e.g. a 1 px
# line about 160 px long at scale 2.
sharp_min <- function(scale) 2 * (4 * scale + 1)^2

# Running max (f = pmax) or min (f = pmin) over a (2r+1)^2 window.
window_ext <- function(m, r, f) {
  h <- nrow(m)
  w <- ncol(m)
  out <- m
  for (k in seq_len(min(r, h - 1))) {
    out <- f(out, rbind(m[-(1:k), , drop = FALSE], m[rep(h, k), , drop = FALSE]),
             rbind(m[rep(1, k), , drop = FALSE], m[1:(h - k), , drop = FALSE]))
  }
  m <- out
  for (k in seq_len(min(r, w - 1))) {
    out <- f(out, cbind(m[, -(1:k), drop = FALSE], m[, rep(w, k), drop = FALSE]),
             cbind(m[, rep(1, k), drop = FALSE], m[, 1:(w - k), drop = FALSE]))
  }
  out
}

# Pixels of `a` outside the local range of `b` (and vice versa).
envelope_diff <- function(a, b, r, tol) {
  a > window_ext(b, r, pmax) + tol | a < window_ext(b, r, pmin) - tol |
    b > window_ext(a, r, pmax) + tol | b < window_ext(a, r, pmin) - tol
}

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
  size_ok <- all(abs(dim(out)[1:2] - c(h, w)) <= size_tol)
  out0 <- out
  size_note <- if (!identical(dim(out)[1:2], dim(ref)[1:2])) {
    sprintf("size %dx%d, reference %dx%d", dim(out)[2], dim(out)[1], w, h)
  } else {
    ""
  }
  out <- resize_nearest(out, h, w)
  pr <- premultiply(ref)
  po <- premultiply(out)
  d <- matrix(0, h, w)
  sharp <- matrix(FALSE, h, w)
  for (k in 1:4) {
    d <- pmax(d, abs(box_blur(pr[, , k], scale) - box_blur(po[, , k], scale)))
    sharp <- sharp | envelope_diff(pr[, , k], po[, , k], scale, pixel_tol)
  }
  bad <- d > pixel_tol
  blob <- sum(box_blur(bad * 1, 2 * scale) > 0.999)
  write_diff(ref, d, bad, sharp, diff_file)
  list(score = 100 * mean(bad), bad_px = sum(bad), mean = 100 * mean(d), blob = blob,
       sharp = sum(sharp), size_ok = size_ok, out_w = dim(out0)[2], out_h = dim(out0)[1],
       ref_w = w, ref_h = h, note = size_note)
}

# Faded grey reference with differing pixels in red, unblurred (sharp)
# differences in blue.
write_diff <- function(ref, d, bad, sharp, file) {
  grey <- (0.3 * ref[, , 1] + 0.59 * ref[, , 2] + 0.11 * ref[, , 3]) * ref[, , 4] +
    (1 - ref[, , 4])
  base <- 0.75 + 0.25 * grey
  intensity <- pmin(1, d * 3)
  img <- array(0, c(dim(d), 3))
  img[, , 1] <- ifelse(bad, 1, base * (1 - intensity) + intensity)
  img[, , 2] <- ifelse(bad, 0, base * (1 - intensity))
  img[, , 3] <- ifelse(bad, 0, base * (1 - intensity))
  only_sharp <- sharp & !bad
  img[, , 1][only_sharp] <- 0
  img[, , 2][only_sharp] <- 0.35
  img[, , 3][only_sharp] <- 1
  png::writePNG(img, file)
}
