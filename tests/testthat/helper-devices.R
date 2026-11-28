count_pdf_pages <- function(file) {
  raw <- readBin(file, "raw", file.size(file))
  length(grepRaw("/Type /Page[^s]", raw, all = TRUE))
}

close_devices <- function(devs) {
  for (d in rev(devs)) {
    if (d %in% dev.list()) dev.off(d)
  }
}
