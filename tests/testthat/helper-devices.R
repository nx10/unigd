count_pdf_pages <- function(file) {
  raw <- readBin(file, "raw", file.size(file))
  length(grepRaw("/Type /Page[^s]", raw, all = TRUE))
}

close_devices <- function(devs) {
  for (d in rev(devs)) {
    if (d %in% dev.list()) dev.off(d)
  }
}

# Give queued R thread tasks a chance to run (event processing differs by
# platform: Sys.sleep() runs input handlers on POSIX, evaluation pumps window
# messages on Windows).
pump_events <- function(rounds = 20) {
  for (i in seq_len(rounds)) {
    Sys.sleep(0.01)
    x <- 0
    for (j in 1:2000) x <- x + 1
  }
}
