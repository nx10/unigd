# Run cases in worker processes (callr sessions). A worker that crashes or
# exceeds `timeout` seconds costs only its current case, which becomes error
# rows; the worker is replaced and the remaining cases continue.

# Loaded into each worker.
worker_init <- function(visual_dir) {
  for (f in list.files(file.path(visual_dir, "R"), "\\.R$", full.names = TRUE)) {
    source(f, local = globalenv())
  }
  source(file.path(visual_dir, "cases.R"), local = globalenv())
  suppressPackageStartupMessages({
    library(unigd)
    library(graphics)
    library(grDevices)
  })
  invisible(TRUE)
}

worker_run <- function(name, cfg) {
  run_case_safe(visual_cases[[name]], cfg)
}

worker_new <- function(cfg) {
  rs <- callr::r_session$new(wait = TRUE)
  rs$run(worker_init, list(cfg$visual_dir))
  rs
}

relay_output <- function(r) {
  out <- c(r$stdout, r$stderr)
  out <- out[!is.null(out) & nzchar(out)]
  if (length(out)) message(sub("[\r\n]+$", "", paste(out, collapse = "")))
}

run_pool <- function(cases, cfg, jobs, timeout) {
  queue <- names(cases)
  results <- list()
  workers <- list()
  running <- list()
  on.exit(for (w in workers) try(w$close(), silent = TRUE))
  jobs <- max(1L, min(jobs, length(queue)))
  for (i in seq_len(jobs)) workers[[i]] <- worker_new(cfg)

  while (length(queue) || length(running)) {
    for (i in seq_along(workers)) {
      if (is.null(running[[as.character(i)]]) && length(queue)) {
        name <- queue[1]
        queue <- queue[-1]
        workers[[i]]$call(worker_run, list(name, cfg))
        running[[as.character(i)]] <- list(name = name, start = Sys.time())
      }
    }
    for (key in names(running)) {
      job <- running[[key]]
      if (is.null(job)) next
      w <- workers[[as.integer(key)]]
      state <- w$poll_process(100)
      elapsed <- as.numeric(Sys.time() - job$start, units = "secs")
      msg <- NULL
      if (state == "ready") {
        r <- tryCatch(w$read(), error = function(e) list(code = 501, error = e))
        relay_output(r)
        if (identical(as.integer(r$code), 200L) && is.null(r$error)) {
          results[[job$name]] <- r$result
        } else {
          msg <- paste("worker failed:", first_line(conditionMessage(r$error %||% simpleError("unknown"))))
        }
      } else if (elapsed > timeout) {
        msg <- sprintf("timed out after %d s", timeout)
      }
      if (!is.null(msg)) {
        message(sprintf("  %-24s %s", job$name, msg))
        results[[job$name]] <- error_rows(cases[[job$name]], cfg, msg)
        if (!w$is_alive() || elapsed > timeout) {
          try(w$kill(), silent = TRUE)
          workers[[as.integer(key)]] <- worker_new(cfg)
        }
      }
      if (state == "ready" || !is.null(msg)) running[[key]] <- NULL
    }
  }
  for (w in workers) {
    try(w$run(function() close_chrome()), silent = TRUE)
  }
  results[names(cases)]
}

# In-process fallback (no callr, or --jobs=0 for debugging): errors are still
# caught, but a crash ends the run.
run_sequential <- function(cases, cfg) {
  on.exit(close_chrome())
  lapply(cases, run_case_safe, cfg = cfg)
}
