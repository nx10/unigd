# Run cases in worker processes (callr sessions). A worker that crashes or
# exceeds `timeout` seconds costs only its current case, which becomes error
# rows; the worker (with its Ghostscript, LaTeX and Chrome children) is
# killed and replaced, and the remaining cases continue. When workers cannot
# be started, the cases left become error rows: a report is always written.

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

# Retried once; NULL when no worker can be started.
worker_new <- function(cfg) {
  for (attempt in 1:2) {
    w <- tryCatch({
      rs <- callr::r_session$new(wait = TRUE)
      rs$run(worker_init, list(cfg$visual_dir))
      rs
    }, error = function(e) {
      message("  could not start a worker: ", first_line(conditionMessage(e)))
      NULL
    })
    if (!is.null(w)) return(w)
  }
  NULL
}

# Kill a worker and every process it started.
worker_kill <- function(w) {
  if (is.null(w)) return(invisible())
  tryCatch(w$kill_tree(), error = function(e) try(w$kill(), silent = TRUE))
  invisible()
}

# Ask the worker to close its Chrome session, but never wait long for it.
worker_close <- function(w, wait_ms = 10000) {
  if (is.null(w)) return(invisible())
  ok <- tryCatch({
    w$call(function() close_chrome())
    w$poll_process(wait_ms) == "ready" && !is.null(w$read())
  }, error = function(e) FALSE)
  if (ok) try(w$close(), silent = TRUE) else worker_kill(w)
  invisible()
}

relay_output <- function(r) {
  out <- c(r$stdout, r$stderr)
  out <- out[!is.null(out) & nzchar(out)]
  if (length(out)) message(sub("[\r\n]+$", "", paste(out, collapse = "")))
}

# Messages a running call forwards (code 301).
relay_message <- function(r) {
  m <- r$message
  txt <- if (inherits(m, "condition")) conditionMessage(m) else paste(m, collapse = " ")
  if (length(txt) && nzchar(txt)) message(sub("[\r\n]+$", "", txt))
}

remove_case_outputs <- function(name, cfg) {
  for (d in c(cfg$img_dir, cfg$raw_dir)) {
    unlink(list.files(d, paste0("^", name, "__"), full.names = TRUE))
  }
}

run_pool <- function(cases, cfg, jobs, timeout) {
  queue <- names(cases)
  results <- list()
  running <- list()
  jobs <- max(1L, min(jobs, length(queue)))
  workers <- lapply(seq_len(jobs), function(i) worker_new(cfg))
  on.exit(for (w in workers) worker_kill(w))

  fail <- function(name, msg) {
    message(sprintf("  %-24s %s", name, msg))
    results[[name]] <<- error_rows(cases[[name]], cfg, msg)
  }

  # Start `name` on worker slot i, replacing the worker once if needed.
  start <- function(i, name) {
    for (attempt in 1:2) {
      if (is.null(workers[[i]])) workers[i] <<- list(worker_new(cfg))
      if (is.null(workers[[i]])) break
      ok <- tryCatch({
        workers[[i]]$call(worker_run, list(name, cfg))
        TRUE
      }, error = function(e) FALSE)
      if (ok) {
        running[[as.character(i)]] <<- list(name = name, start = Sys.time())
        return(TRUE)
      }
      worker_kill(workers[[i]])
      workers[i] <<- list(NULL)
    }
    FALSE
  }

  while (length(queue) || length(running)) {
    for (i in seq_along(workers)) {
      if (is.null(running[[as.character(i)]]) && length(queue)) {
        name <- queue[1]
        queue <- queue[-1]
        if (!start(i, name)) fail(name, "could not start the case in a worker")
      }
    }
    if (!length(running)) next
    for (key in names(running)) {
      job <- running[[key]]
      i <- as.integer(key)
      w <- workers[[i]]
      state <- tryCatch(w$poll_process(100), error = function(e) "dead")
      elapsed <- as.numeric(Sys.time() - job$start, units = "secs")
      msg <- NULL
      done <- FALSE
      if (state == "ready") {
        r <- tryCatch(w$read(), error = function(e) list(code = 501L, error = e))
        code <- as.integer(r$code %||% 501L)
        if (code == 301L) {
          relay_message(r)
          next
        }
        relay_output(r)
        done <- TRUE
        if (code == 200L && is.null(r$error)) {
          results[[job$name]] <- r$result
        } else {
          err <- r$error %||% simpleError(paste("code", code))
          msg <- paste("worker failed:", first_line(conditionMessage(err)))
        }
      } else if (state == "dead" || !w$is_alive()) {
        done <- TRUE
        msg <- "worker died"
      } else if (elapsed > timeout) {
        done <- TRUE
        msg <- sprintf("timed out after %d s", timeout)
      }
      if (!is.null(msg)) {
        remove_case_outputs(job$name, cfg)
        fail(job$name, msg)
        # replaced lazily by start()
        worker_kill(w)
        workers[i] <- list(NULL)
      }
      if (done) running[[key]] <- NULL
    }
  }
  for (w in workers) worker_close(w)
  workers <- list()
  results[names(cases)]
}

# In-process fallback (no callr, or --jobs=0 for debugging): errors are still
# caught, but a crash ends the run.
run_sequential <- function(cases, cfg) {
  on.exit(close_chrome())
  lapply(cases, run_case_safe, cfg = cfg)
}
