# unigd (development version)

- Now requires R >= 4.3.0. unigd uses C++17 (`std::string_view`), and R 4.3 is the first release that compiles packages as C++17 by default.
- Re-rendering a plot at a new size, removing a plot and `ugd_clear()` now act on the unigd device itself. Before, they replayed into and resized whichever device was current (e.g. an open `png()` or `pdf()`), and `reset_par` was applied to that device.
- `reset_par = TRUE` now records the graphics parameters of the new unigd device. Before, it read them from the previously current device, which could open a stray default device.
- Removing a plot by an invalid index or an unknown plot ID no longer removes the newest plot or corrupts the plot history, and removing an earlier plot no longer drops later drawing on the current plot.
- Drawing operations buffered before a clipping change now keep their clipping region.
- A re-render requested by a client (e.g. 'httpgd' after a browser resize) while a plot is being drawn no longer replays the display list in the middle of the drawing, which made grid and 'ggplot2' code fail with `no applicable method for 'depth' applied to an object of class "NULL"` (reported in httpgd issue 184). The stored plot is returned at its current size instead, and the client is notified to ask again once the drawing (or at the latest the top-level call) has finished. Client requests that arrive while unigd replays, removes or clears plots, and removes or clears that arrive while R draws, are deferred instead of running nested; requests still deferred after 10 seconds fail.
- C API: render, remove and clear calls fail instead of blocking once the device is closing, so `dev.off()` no longer deadlocks while a client (e.g. 'httpgd') waits for one of them. C++ exceptions no longer escape the C API, device handles can be released from any thread (the device itself is always released on R's main thread), and attaching to a device that is not a unigd device fails instead of causing undefined behaviour.
- Fixed a missing GC protection in `ugd_state()` when a client is attached.
- Windows: reloading the package (e.g. with `pkgload::load_all()`) no longer sends R thread tasks to the window of the previous DLL instance. On all platforms, C API calls fail instead of hanging if the R thread notification channel could not be created.
- All `ugd_*()` functions now accept plain device numbers (e.g. `which = 2`), not only the named values returned by `dev.cur()`, and give a clear error for devices that are not open or not unigd devices. `ugd_close()` ignores such devices instead of failing.
- `ugd_render()` and `ugd_save()` no longer print the plot ID and device number when called with a plot ID.
- `ugd_render_inline()` and `ugd_save_inline()` now render and close only the device they created, also when the plotting code opens another device or fails, and make the previously current device current again.
- Now requires 'systemfonts' >= 1.3.0 (for the `weight` argument of `font_info()`) and 'cpp11' >= 0.5.4.
- Fixed leading, trailing and repeated spaces being dropped from text in SVG output, which made labels (e.g. from plotmath or 'latex2exp') look stretched. Text now preserves whitespace like 'svglite' (#45).
- SVG background rectangles now use absolute sizes instead of percentages, which some renderers (e.g. Qt) do not support (#51).
- Fixed compilation on Termux/Android, where `fd_set` was undefined (#52).
- Font resolution (font file, weight, family name and font features) is now cached per font family and face, instead of being looked up for every string metric and text draw call. This reduces overhead in text heavy plots. The vendored 'svglite' font utilities were removed.
- Rewrote the build configuration. `configure` now checks every library (zlib, libpng, cairo, libtiff) by compiling and linking a test program with R's compilers and flags, using pkg-config, R's configured paths or explicit flags (`UNIGD_<LIB>_CFLAGS`, `UNIGD_<LIB>_LIBS`, `INCLUDE_DIR`, `LIB_DIR`). Missing required libraries (libpng, zlib) now fail with install hints instead of failing later at link time, and a summary lists which optional features were built.
- Optional features can be turned off with `UNIGD_NO_CAIRO=1` or `UNIGD_NO_TIFF=1`, on all platforms.
- macOS: `configure` no longer downloads libraries at install time (autobrew). It uses the static libraries R was built with (on CRAN, `/opt/R/<arch>`) or Homebrew via pkg-config, and never links X11, so cairo-enabled builds no longer depend on XQuartz.
- Fixed cairo being reported as found when it could not be linked, and linking with static libtiff (`-ltiffxx` now precedes `-ltiff`).
- Windows: `Makevars.win` uses pkg-config (Rtools 4.3 and newer) instead of a hand-maintained library list, and supports the same `UNIGD_NO_*` switches.

# unigd 0.2.0

- Now requires R >= 4.2.0.
- Upgraded vendored fmt library to 12.1.0.
- Fixed compiler warnings (clang 17, GCC 15).
- Modernized build configuration.
- Added C/C++ API and benchmark vignettes.

# unigd 0.1.3

- Added missing standard library include for GCC 15.
- Drop 'C++14' requirement.

# unigd 0.1.2

- Fixed an issue that made unigd crash when rendering without any plots in the history on some platforms.
- Update installation instructions (thanks @huangyxi).
- Minor internal improvements.

# unigd 0.1.1

- Fix issues with 'libtiff'. (Thanks @benz0li)
- Update linking on Windows for upcoming version of 'Rtools'. (Thanks @kalibera)

# unigd 0.1.0

- Split graphics rendering and R interface from 'httpgd'.
- Large refactoring and rewrite.
- Add async C client API.
- Add custom inter process communication layer.
- Add TIFF renderer.
- Add Base64 PNG renderer.
- Fix crash when querying capabilities on R 4.2.
- Improve testing.
- Many small fixes and improvements.
