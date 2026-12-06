test_that("re-rendering does not replay into or resize the current device", {
  ugd(width = 400, height = 300)
  d <- dev.cur()
  plot(1:10)
  text(5, 5, "c1_marker")

  tf <- tempfile(fileext = ".pdf")
  pdf(tf, width = 3, height = 2)
  other <- dev.cur()
  on.exit(close_devices(c(d, other)))

  svg <- ugd_render(width = 800, height = 600, which = d)

  expect_equal(dev.cur(), other)
  expect_equal(dev.size("in"), c(3, 2))
  expect_false(ugd_state(d)$active)
  expect_match(svg, "c1_marker", fixed = TRUE)
  expect_match(svg, 'width="800.00"', fixed = TRUE)

  dev.off(other)
  expect_equal(count_pdf_pages(tf), 0)
})

test_that("removing a plot does not replay into the current device", {
  ugd(width = 400, height = 300)
  d <- dev.cur()
  plot.new()
  text(0.5, 0.5, "first_plot")
  plot.new()
  text(0.5, 0.5, "second_plot")

  tf <- tempfile(fileext = ".pdf")
  pdf(tf, width = 3, height = 2)
  other <- dev.cur()
  on.exit(close_devices(c(d, other)))

  expect_true(ugd_remove(which = d))
  expect_equal(dev.cur(), other)
  expect_equal(dev.size("in"), c(3, 2))
  expect_equal(ugd_state(d)$hsize, 1)
  expect_match(ugd_render(which = d), "first_plot", fixed = TRUE)

  dev.off(other)
  expect_equal(count_pdf_pages(tf), 0)
})

test_that("reset_par is captured from and applied to the unigd device", {
  pdf(NULL)
  other <- dev.cur()
  par(mar = c(0, 0, 0, 0))
  ugd(reset_par = TRUE)
  d <- dev.cur()
  on.exit(close_devices(c(other, d)))
  default_mar <- par("mar")
  expect_false(isTRUE(all.equal(default_mar, c(0, 0, 0, 0))))

  par(mar = c(1, 1, 1, 1))
  plot.new()
  dev.set(other)
  ugd_clear(which = d)
  expect_equal(dev.cur(), other)
  expect_equal(par("mar"), c(0, 0, 0, 0))
  dev.set(d)
  expect_equal(par("mar"), default_mar)
})

test_that("reset_par does not open another device", {
  skip_if(!is.null(dev.list()), "other devices are open")
  ugd(reset_par = TRUE)
  on.exit(dev.off())
  expect_equal(names(dev.list()), "unigd")
})

test_that("removing an invalid page index changes nothing", {
  ugd()
  on.exit(dev.off())
  plot.new()
  text(0.5, 0.5, "page_one")
  plot.new()
  text(0.5, 0.5, "page_two")

  expect_false(ugd_remove(page = 5))
  expect_false(ugd_remove(page = -5))
  expect_equal(ugd_state()$hsize, 2)

  text(0.5, 0.2, "still_drawing")
  svg <- ugd_render(page = 2)
  expect_match(svg, "page_two", fixed = TRUE)
  expect_match(svg, "still_drawing", fixed = TRUE)
  expect_match(ugd_render(page = 1, width = 300, height = 200), "page_one",
               fixed = TRUE)
})

test_that("removing an earlier page keeps drawing on the current page", {
  ugd()
  on.exit(dev.off())
  for (i in 1:3) {
    plot.new()
    text(0.5, 0.5, paste0("label_", i))
  }
  expect_true(ugd_remove(page = 1))
  expect_equal(ugd_state()$hsize, 2)

  text(0.5, 0.2, "after_remove")
  svg <- ugd_render(page = 0)
  expect_match(svg, "label_3", fixed = TRUE)
  expect_match(svg, "after_remove", fixed = TRUE)

  # Re-render both remaining pages through the history (new size).
  p1 <- ugd_render(page = 1, width = 300, height = 200)
  expect_match(p1, "label_2", fixed = TRUE)
  expect_no_match(p1, "label_1", fixed = TRUE)
  expect_no_match(p1, "label_3", fixed = TRUE)
  p2 <- ugd_render(page = 2, width = 310, height = 210)
  expect_match(p2, "label_3", fixed = TRUE)
  expect_match(p2, "after_remove", fixed = TRUE)

  text(0.5, 0.8, "after_rerender")
  expect_match(ugd_render(page = 0), "after_rerender", fixed = TRUE)
})

test_that("removing the only page leaves the device usable", {
  ugd()
  on.exit(dev.off())
  plot.new()
  text(0.5, 0.5, "only_page")
  expect_true(ugd_remove())
  expect_equal(ugd_state()$hsize, 0)
  expect_false(ugd_remove())

  plot.new()
  text(0.5, 0.5, "new_page")
  expect_equal(ugd_state()$hsize, 1)
  expect_match(ugd_render(), "new_page", fixed = TRUE)
})

test_that("removing a page by a stale plot ID fails", {
  ugd()
  on.exit(dev.off())
  plot.new()
  plot.new()
  first <- ugd_id(1)
  expect_true(ugd_remove(page = first))
  expect_error(ugd_remove(page = first), "Not a valid plot ID")
  expect_error(ugd_render(page = first), "Not a valid plot ID")
  expect_equal(ugd_state()$hsize, 1)
})

test_that("a re-render requested while grid draws is served without a replay", {
  skip_on_wasm("calls the C API from another thread")
  # httpgd issue 184: a replay in the middle of grid.draw() reset grid's
  # viewport tree, and the running code then failed in upViewport()/depth().
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  grid::grid.rect()
  st <- new.env()
  st$armed <- TRUE
  served <- grDevices::recordGraphics(
    if (st$armed) {
      st$armed <- FALSE
      grid::pushViewport(grid::viewport(name = "probe"))
      unigd_test_call_start_(d, "render", 333, 222)
      done <- unigd_test_call_poll_(2000)
      grid::upViewport()
      done
    },
    list(st = st, d = d),
    getNamespace("unigd")
  )
  res <- unigd_test_call_finish_()
  expect_true(served)
  expect_true(res$finished)
  expect_true(res$ok)

  # The client got a stale size; it is told to ask again once the top-level
  # task has finished.
  before <- unigd_test_state_changes_()
  unigd_toplevel_()
  expect_equal(unigd_test_state_changes_(), before + 1)
  unigd_toplevel_()
  expect_equal(unigd_test_state_changes_(), before + 1)

  expect_match(ugd_render(width = 333, height = 222), 'width="333.00"', fixed = TRUE)
})

test_that("a re-render between top-level grid calls replays consistently", {
  skip_on_wasm("calls the C API from another thread")
  # Each top-level grid call is recorded on the display list, so a replay
  # between them restores the same viewport tree. This also holds without the
  # drawing guard (checked manually); the test keeps it that way.
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  grid::pushViewport(grid::viewport(name = "a", layout = grid::grid.layout(2, 2)))
  grid::pushViewport(grid::viewport(layout.pos.row = 1, layout.pos.col = 2, name = "b"))
  unigd_test_call_start_(d, "render", 333, 222)
  expect_true(unigd_test_call_poll_(2000))
  grid::grid.text("between_calls")
  grid::upViewport()
  grid::upViewport()
  expect_null(grid::current.vpPath())
  res <- unigd_test_call_finish_()
  expect_true(res$ok)
  expect_match(ugd_render(width = 333, height = 222), "between_calls", fixed = TRUE)
})

test_that("an error caught inside grid.draw() does not defer requests forever", {
  skip_on_wasm("calls the C API from another thread")
  # recordGraphics stays FALSE after an error caught inside a recorded
  # operation (GEonExit() only runs on jumps to top level).
  ugd()
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  grid::grid.newpage()
  plot.new()
  bad <- grid::grob(cl = "unigd_test_bad_grob")
  registerS3method("drawDetails", "unigd_test_bad_grob",
                   function(x, recording) stop("boom"),
                   envir = asNamespace("grid"))
  expect_error(grid::grid.draw(bad), "boom")
  unigd_toplevel_() # what the task callback does after the top-level call
  unigd_test_call_start_(d, "remove", 0, 0)
  expect_true(unigd_test_call_poll_(2000))
  res <- unigd_test_call_finish_()
  expect_true(res$ok)
})

test_that("C API calls that arrive during a replay are deferred, not nested", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "replay_probe")
  st <- new.env()
  st$armed <- FALSE
  st$done <- NA
  grDevices::recordGraphics(
    if (st$armed) {
      st$armed <- FALSE
      unigd_test_call_start_(d, "remove", 0, 0)
      st$done <- unigd_test_call_poll_(200)
    },
    list(st = st, d = d),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  svg <- ugd_render(width = 300, height = 200) # replays the display list
  expect_false(st$done)
  expect_match(svg, "replay_probe", fixed = TRUE)

  # The deferred remove runs once the replay is over.
  res <- unigd_test_call_finish_()
  expect_true(res$finished)
  expect_true(res$ok)
  expect_equal(ugd_state()$hsize, 0)
})

test_that("a render that R does not start in time returns the stored plot", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "busy_probe")
  upid <- ugd_state()$upid

  # R's main thread is busy in C code that processes no events (like a long
  # computation) while the request waits.
  blk <- unigd_test_call_start_wait_(d, "render", 333, 222, 300, 5000)
  expect_true(blk$finished)
  expect_gte(blk$seconds, 0.25)
  expect_lt(blk$seconds, 2)

  # The queued task is skipped once R runs it (on Windows R may already have
  # done so), and the client is notified.
  res <- unigd_test_call_finish_()
  expect_equal(res$status, "busy")
  expect_true(res$ok)
  expect_match(res$output, "busy_probe", fixed = TRUE)
  expect_match(res$output, 'width="400.00"', fixed = TRUE)
  expect_equal(unigd_test_state_changes_(), blk$state_changes + 1)
  expect_gt(ugd_state()$upid, upid)
  expect_match(ugd_render(), 'width="400.00"', fixed = TRUE)
  expect_match(ugd_render(width = 333, height = 222), 'width="333.00"', fixed = TRUE)
})

test_that("remove and clear that R does not start in time are not done", {
  skip_on_wasm("calls the C API from another thread")
  on.exit(unigd_test_call_finish_())
  for (op in c("remove", "clear")) {
    ugd()
    d <- dev.cur()
    plot.new()
    plot.new()
    blk <- unigd_test_call_start_wait_(d, op, 0, 0, 200, 5000)
    expect_true(blk$finished)
    expect_lt(blk$seconds, 2)
    res <- unigd_test_call_finish_()
    expect_equal(res$status, "busy")
    expect_false(res$ok)
    expect_equal(ugd_state()$hsize, 2)
    dev.off(d)
  }
})

test_that("a started call is waited for past the wait", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "slow_replay")
  st <- new.env()
  st$armed <- FALSE
  grDevices::recordGraphics(
    if (st$armed) Sys.sleep(0.5),
    list(st = st),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  unigd_test_call_start_wait_(d, "render", 333, 222, 100, 0)
  expect_true(unigd_test_call_poll_(5000))
  res <- unigd_test_call_finish_()
  expect_equal(res$status, "ok")
  expect_gte(res$seconds, 0.5)
  expect_match(res$output, 'width="333.00"', fixed = TRUE)
})

test_that("a render with a wait of 0 queues nothing", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  blk <- unigd_test_call_start_wait_(d, "render", 333, 222, 0, 5000)
  expect_true(blk$finished)
  expect_lt(blk$seconds, 0.5)
  res <- unigd_test_call_finish_()
  expect_equal(res$status, "busy")
  expect_false(res$ok)
  expect_equal(unigd_test_state_changes_(), blk$state_changes)
  dev.off(d)

  # The stored size needs no R thread.
  ugd(width = 400, height = 300)
  d <- dev.cur()
  plot.new()
  unigd_test_call_start_wait_(d, "render", 400, 300, 0, 5000)
  res <- unigd_test_call_finish_()
  expect_equal(res$status, "ok")
})

test_that("calls without a wait keep waiting for R", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  # Longer than the waits of the *_wait calls in clients like httpgd.
  blk <- unigd_test_call_start_wait_(d, "render", 333, 222, -1, 2000)
  expect_false(blk$finished)
  expect_true(unigd_test_call_poll_(5000))
  res <- unigd_test_call_finish_()
  expect_true(res$ok)
  expect_match(res$output, 'width="333.00"', fixed = TRUE)
})

test_that("renders from the page store see the last complete page during a replay", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "replay_snapshot")
  st <- new.env()
  st$armed <- FALSE
  grDevices::recordGraphics(
    if (st$armed) {
      st$armed <- FALSE
      # The page is being rebuilt at 300 x 200 now: a stored-size render
      # gets the previous, complete page without waiting for the replay.
      unigd_test_call_start_wait_(d, "render", 400, 300, 200, 0)
      Sys.sleep(0.6)
      # Finished while the replay is still running.
      st$done_in_replay <- unigd_test_call_poll_(0)
    },
    list(st = st, d = d),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  expect_match(ugd_render(width = 300, height = 200), 'width="300.00"', fixed = TRUE)
  res <- unigd_test_call_finish_()
  expect_true(st$done_in_replay)
  expect_equal(res$status, "ok")
  expect_match(res$output, "replay_snapshot", fixed = TRUE)
  expect_match(res$output, 'width="400.00"', fixed = TRUE)
})

test_that("the API revision is read from info()", {
  expect_equal(unigd_test_api_revision_(), 1L)
})

test_that("tasks queued while R thread tasks run wait for the next round", {
  # Clients that keep queuing tasks must not keep R from running its code.
  expect_equal(unigd_test_task_batches_(3), 1:3)
})

test_that("replaying, removing or clearing from code a replay runs is an error", {
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  plot.new()
  st <- new.env()
  st$armed <- FALSE
  grDevices::recordGraphics(
    if (st$armed) {
      st$armed <- FALSE
      st$render <- tryCatch(ugd_render(width = 200, height = 100),
                            error = conditionMessage)
      st$clear <- tryCatch(ugd_clear(), error = conditionMessage)
    },
    list(st = st),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  ugd_render(width = 300, height = 200)
  expect_match(st$render, "being replayed", fixed = TRUE)
  expect_match(st$clear, "being replayed", fixed = TRUE)
  expect_equal(ugd_state()$hsize, 1)
})

test_that("a replay that fails warns and keeps what it drew at the new size", {
  ugd(width = 300, height = 200)
  plot.new()
  expected <- grconvertX(0.5, "user", "device")
  dev.off()

  ugd(width = 400, height = 300)
  on.exit(dev.off())
  plot.new()
  st <- new.env()
  st$armed <- FALSE
  grDevices::recordGraphics(
    if (st$armed) stop("replay boom"),
    list(st = st),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  expect_warning(
    svg <- ugd_render(width = 300, height = 200),
    "Replaying the plot failed: replay boom"
  )
  expect_match(svg, 'width="300.00"', fixed = TRUE)
  st$armed <- FALSE
  # The device is consistent at the new size: later drawing lands there.
  points(0.5, 0.5)
  json <- ugd_render(as = "json")
  circle <- regmatches(json, regexpr('"type": "circle"[^}]*', json))
  x <- as.numeric(sub('.*"x": ([0-9.]+).*', "\\1", circle))
  expect_equal(x, expected, tolerance = 0.01)
})

test_that("a plot with nothing to replay is served at its stored size", {
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  dev.control(displaylist = "inhibit")
  plot.new()
  text(0.5, 0.5, "not_recorded")
  svg <- ugd_render(width = 300, height = 200)
  expect_match(svg, 'width="400.00"', fixed = TRUE)
  expect_match(svg, "not_recorded", fixed = TRUE)
})

test_that("an interrupted replay is replayed again before it is rendered", {
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  plot.new()
  text(0.5, 0.5, "interrupt_probe")
  st <- new.env()
  st$jump <- FALSE
  grDevices::recordGraphics(
    {
      st$runs <- st$runs + 1
      if (st$jump) invokeRestart("unigd_test_jump")
    },
    list(st = st),
    getNamespace("unigd")
  )
  st$runs <- 0
  st$jump <- TRUE
  # A jump that is not an R error (like an interrupt) leaves the replay and
  # reaches the caller.
  res <- withRestarts(
    ugd_render(width = 300, height = 200),
    unigd_test_jump = function() "jumped"
  )
  expect_equal(res, "jumped")
  expect_equal(st$runs, 1)
  st$jump <- FALSE
  # The partial page is kept, but replayed again before it is rendered.
  svg <- ugd_render(width = 300, height = 200)
  expect_equal(st$runs, 2)
  expect_match(svg, 'width="300.00"', fixed = TRUE)
  expect_match(svg, "interrupt_probe", fixed = TRUE)
  ugd_render(width = 300, height = 200)
  expect_equal(st$runs, 2)
})

test_that("a replay error without a message warns with a fallback text", {
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  plot.new()
  st <- new.env()
  st$armed <- FALSE
  grDevices::recordGraphics(
    if (st$armed) stop(""),
    list(st = st),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  expect_warning(
    ugd_render(width = 300, height = 200),
    "^Replaying the plot failed[.]$"
  )
})

test_that("a graphics call that draws nothing keeps an interrupted page incomplete", {
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  plot.new()
  st <- new.env()
  st$jump <- FALSE
  st$runs <- 0
  grDevices::recordGraphics(
    {
      st$runs <- st$runs + 1
      if (st$jump) invokeRestart("unigd_test_jump")
    },
    list(st = st),
    getNamespace("unigd")
  )
  st$runs <- 0
  st$jump <- TRUE
  withRestarts(
    ugd_render(width = 300, height = 200),
    unigd_test_jump = function() NULL
  )
  st$jump <- FALSE
  points(NA, NA) # a graphics call that draws nothing
  ugd_render(width = 300, height = 200)
  expect_equal(st$runs, 2)
})

# Draws the first rectangle, then fails on the second fill when st$armed.
record_failing_rects <- function(st) {
  grDevices::recordGraphics(
    if (st$armed) {
      grid::grid.rect(
        x = c(0.25, 0.75), width = 0.1, height = 0.1,
        gp = grid::gpar(fill = c("#FF0000", "nosuchcolour"))
      )
    },
    list(st = st),
    getNamespace("unigd")
  )
}

test_that("a replay that fails inside a graphics call leaves no partial drawing", {
  ugd(width = 400, height = 300)
  on.exit(dev.off())
  plot.new()
  st <- new.env()
  st$armed <- FALSE
  record_failing_rects(st)
  st$armed <- TRUE
  expect_warning(ugd_render(width = 300, height = 200), "nosuchcolour")
  st$armed <- FALSE
  points(0.5, 0.5)
  expect_no_match(ugd_render(width = 300, height = 200), "#FF0000", fixed = TRUE)
})

test_that("a replay that fails inside a graphics call does not defer C API calls", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  plot.new()
  st <- new.env()
  st$armed <- FALSE
  record_failing_rects(st)
  st$armed <- TRUE
  expect_warning(ugd_render(width = 300, height = 200), "nosuchcolour")
  st$armed <- FALSE
  unigd_test_call_start_(d, "remove", 0, 0)
  expect_true(unigd_test_call_poll_(2000))
  expect_true(unigd_test_call_finish_()$ok)
  expect_equal(ugd_state()$hsize, 1)
})

# Renders the newest plot of device d at 300 x 200 from another thread and
# runs queued tasks until it has finished, then lets R check for interrupts.
# Returns whether R raised one (on Windows the task may already run while R
# evaluates code).
render_raises_interrupt <- function(d) {
  tryCatch(
    {
      unigd_test_call_start_(d, "render", 300, 200)
      unigd_test_call_poll_(5000)
      x <- 0
      for (i in 1:5000) x <- x + 1
      FALSE
    },
    interrupt = function(e) TRUE
  )
}

test_that("an R error in a C API call fails it without raising an interrupt", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  st <- new.env()
  st$armed <- FALSE
  grDevices::recordGraphics(
    if (st$armed) stop("replay boom"),
    list(st = st),
    getNamespace("unigd")
  )
  st$armed <- TRUE
  # The replay's warning becomes an R error in the call.
  old <- options(warn = 2)
  on.exit(options(old), add = TRUE, after = FALSE)
  out <- capture.output(interrupted <- render_raises_interrupt(d), type = "message")
  options(old)
  expect_false(interrupted)
  expect_match(paste(out, collapse = "\n"), "replay boom", fixed = TRUE)
  expect_false(unigd_test_call_finish_()$ok)
})

test_that("an interrupt in a C API call is raised in R afterwards", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "interrupt_probe")
  st <- new.env()
  st$armed <- FALSE
  st$runs <- 0
  grDevices::recordGraphics(
    {
      st$runs <- st$runs + 1
      if (st$armed) {
        st$armed <- FALSE
        # What R signals for a user interrupt.
        signalCondition(structure(list(), class = c("interrupt", "condition")))
      }
    },
    list(st = st),
    getNamespace("unigd")
  )
  st$runs <- 0
  st$armed <- TRUE
  expect_true(render_raises_interrupt(d))
  expect_false(unigd_test_call_finish_()$ok)
  expect_equal(st$runs, 1)
  # The interrupted page is replayed again.
  expect_match(ugd_render(width = 300, height = 200), "interrupt_probe", fixed = TRUE)
  expect_equal(st$runs, 2)
})

test_that("clients may call back in from the state change of a remove", {
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_callback_detach_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "first_plot")
  plot.new()
  unigd_test_callback_attach_(d, 300, 200)
  ugd_remove()
  res <- unigd_test_callback_detach_()
  expect_equal(res$calls, 1)
  expect_equal(res$rendered, 1)
  expect_match(ugd_render(), 'width="300.00"', fixed = TRUE)
})

test_that("a clear notifies clients once R is idle when resetting par() fails", {
  ugd(reset_par = TRUE)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_callback_detach_(), add = TRUE, after = FALSE)
  plot.new()
  unigd_test_callback_attach_(d, 0, 0)
  local_mocked_bindings(par = function(...) stop("par boom"), .package = "graphics")
  expect_error(ugd_clear(), "par boom")
  # Not while the error unwinds, but at the next event processing.
  pump_events()
  expect_equal(unigd_test_callback_detach_()$calls, 1)
  expect_equal(ugd_state()$hsize, 0)
})

# Signals what R signals for a user interrupt when st$armed.
record_interrupt <- function(st) {
  grDevices::recordGraphics(
    {
      st$runs <- st$runs + 1
      if (st$armed) {
        st$armed <- FALSE
        signalCondition(structure(list(), class = c("interrupt", "condition")))
      }
    },
    list(st = st),
    getNamespace("unigd")
  )
}

test_that("an interrupted remove notifies clients only once R is idle", {
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_callback_detach_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "first_plot")
  st <- new.env()
  st$armed <- FALSE
  st$runs <- 0
  record_interrupt(st)
  plot.new()
  # The client renders from its notification, which must not run R code
  # while the interrupt unwinds.
  unigd_test_callback_attach_(d, 300, 200)
  st$armed <- TRUE
  res <- tryCatch(ugd_remove(), interrupt = function(e) "interrupted")
  expect_equal(res, "interrupted")
  pump_events()
  cb <- unigd_test_callback_detach_()
  expect_equal(cb$calls, 1)
  expect_equal(cb$rendered, 1)
  expect_equal(ugd_state()$hsize, 1)
})

test_that("an interrupt while replaying an older plot in a C API call is raised in R", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  text(0.5, 0.5, "first_plot")
  st <- new.env()
  st$armed <- FALSE
  st$runs <- 0
  record_interrupt(st)
  plot.new()
  st$armed <- TRUE
  interrupted <- tryCatch(
    {
      unigd_test_call_start_(d, "render_first", 300, 200)
      unigd_test_call_poll_(5000)
      x <- 0
      for (i in 1:5000) x <- x + 1
      FALSE
    },
    interrupt = function(e) TRUE
  )
  expect_true(interrupted)
  expect_false(unigd_test_call_finish_()$ok)
  expect_match(ugd_render(page = 1, width = 300, height = 200), "first_plot",
    fixed = TRUE
  )
})

test_that("a remove done before an R error in a C API call is reported done", {
  skip_on_wasm("calls the C API from another thread")
  ugd(width = 400, height = 300)
  d <- dev.cur()
  on.exit(close_devices(d))
  on.exit(unigd_test_call_finish_(), add = TRUE, after = FALSE)
  plot.new()
  st <- new.env()
  st$armed <- FALSE
  grDevices::recordGraphics(
    if (st$armed) stop("replay boom"),
    list(st = st),
    getNamespace("unigd")
  )
  plot.new()
  st$armed <- TRUE
  # Replaying the remaining plot fails, and its warning becomes an R error.
  old <- options(warn = 2)
  on.exit(options(old), add = TRUE, after = FALSE)
  unigd_test_call_start_(d, "remove", 0, 0)
  out <- capture.output(done <- unigd_test_call_poll_(5000), type = "message")
  options(old)
  expect_true(done)
  expect_match(paste(out, collapse = "\n"), "replay boom", fixed = TRUE)
  expect_true(unigd_test_call_finish_()$ok)
  expect_equal(ugd_state()$hsize, 1)
})
