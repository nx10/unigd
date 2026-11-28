#' unigd: Universal graphics device
#'
#' Universal graphics device
#'
#' @name unigd-package
#' @useDynLib unigd, .registration=TRUE
"_PACKAGE"

.onLoad <- function(libname, pkgname) {
  unigd_ipc_open_()
  # Tells devices when a top-level task has finished (no drawing in progress).
  remove_toplevel_callback()
  addTaskCallback(function(...) {
    unigd_toplevel_()
    TRUE
  }, name = "unigd")
}

remove_toplevel_callback <- function() {
  if ("unigd" %in% getTaskCallbackNames()) {
    removeTaskCallback("unigd")
  }
}

#' @importFrom grDevices dev.list dev.off
.onUnload <- function (libpath) {
  ugd_close(all = TRUE)
  remove_toplevel_callback()
  unigd_ipc_close_()
  library.dynam.unload("unigd", libpath)
}
