# unigd (development version)

- Fixed a data race in the portable SVG renderers (`svgp`, `svgzp`): their unique IDs came from one random number generator shared by all threads, so concurrent renders from a client's threads (e.g. 'httpgd' serving several requests) could corrupt its state. Each thread now has its own generator.
- C API: new `device_render_create_wait()`, `device_plots_remove_wait()` and `device_plots_clear_wait()` (API revision 1), appended to the API struct, so clients need not wait indefinitely when R does not process events, for example during a long computation or under Rserve (httpgd issue 144). They wait at most `wait_ms` for R to start a request; a request R has started still runs to completion. If R could not run it in time, they return `UNIGD_CALL_BUSY`: a render returns the stored plot at its stored size, a remove or clear does nothing, the queued request is skipped, and the client is notified (with a new `upid`) once R runs tasks again. A wait of 0 only checks whether R would be needed. The existing functions keep waiting as before. `unigd_api_v1_revision()` in `unigd_api.h` tells clients whether the installed unigd has the new functions.
- A replay at a new size (and the replay after removing the newest plot) builds a new page and replaces the stored one when it is complete, so C API renders never see a half rebuilt plot and never wait for the replay. Renders take a reference to the stored page instead of holding the store lock while they render; drawing on a page that a render still uses copies the page first.
- A replay at a new size whose plotting code fails now behaves like R's own devices: the plot keeps what was drawn until the error, at the new size, with a warning ("Replaying the plot failed: ..."), and later drawing is recorded consistently. An interrupt during a replay is passed on to R (also when it happens in a C API request; a remove or clear that was done is still reported as done), and the interrupted plot is replayed again before it is rendered, unless drawing continues on it. A plot with nothing to replay (e.g. with the display list inhibited) is served at its stored size. Replaying, removing or clearing a plot from code that a replay of the same device runs is an error instead of nesting.
- Fixed several cases of the replay and C API changes above. A graphics call that draws nothing no longer marks a plot that an interrupted replay left incomplete as complete, so it is still replayed before it is rendered (unless drawing continues on it); the replay after removing the newest plot is marked incomplete too when interrupted. An R error in a C API request (for example a replay warning turned into an error by `options(warn = 2)`) is printed and fails the request instead of being raised in R as an interrupt; real interrupts are still passed on, on Windows too. After a replay that an error ends inside a graphics call, the call's partial drawing no longer ends up in the open plot and C API requests are no longer deferred until the top-level call has finished. Clients are notified after a remove or clear also when restoring the graphics state fails (at R's next event processing, also after a top-level error), and may call the C API from that notification. A remove or clear that is done counts as done in the C API even if an R error follows. An interrupt while replaying an older plot reaches R intact. Removing the newest plot when the plot before it has no snapshot keeps that plot's stored drawing instead of replaying the removed plot into it.
- Clients notified to ask again after a stale-size render (e.g. while grid draws) now also get a new `upid`, so viewers that refetch only on `upid` changes do so.
- **JSON output format change:** colors in the `json` renderer now keep their alpha. They are written as `"#RRGGBB"` when opaque (as before) and as CSS hex `"#RRGGBBAA"` otherwise (fully transparent colors end in `00`); before, the alpha was dropped, so transparent colors read as opaque, for example transparent as white. Code that parses JSON colors as exactly 7 characters must accept 9.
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
- Cairo renderers (PNG, PDF, PS, EPS, TIFF): paths drawn with `rule = "evenodd"` are now filled with the even-odd rule; a degenerate raster (zero or non-finite scale) is skipped instead of leaving everything drawn after it blank; rasters wider or taller than 32767 pixels are downsampled instead of failing; rendering errors and invalid sizes (non-finite, or more than 32767 pixels per side for PNG and TIFF) now fail with an error ("Rendering failed.") from `ugd_render()` and a null result from the C API instead of returning empty output, and a failed render is no longer retried with a full replay of the plot.
- SVG renderers: dash lengths were 4/3 too long because line widths were not converted from 1/96 in to points. Dashes now match R's Cairo-based devices (`png(type = "cairo")`, `cairo_pdf()`) and 'ragg': each dash and gap is the lty digit times the line width (at least 1) in 1/96 in. R's `pdf()` and `postscript()` additionally shorten dashes and lengthen gaps by one line width for round and square caps; unigd does not. The portable SVG renderer (`svgp`, `svgzp`) now respects the alpha of the background color instead of painting it opaque; font family names and font feature settings are XML escaped; CSS passed as `extra_css` can no longer end the CDATA section early.
- JSON renderer: strings (text, font family, font features) are now JSON escaped, with control characters written as `\u00XX`, and non-finite numbers are written as `null`, so the output is always valid JSON. New fields: `fill` on rects, `rule` (`"winding"` or `"evenodd"`) on paths and `interpolate` on rasters; `lmitre` is now written as a number with decimals instead of being truncated to an integer. Existing field names are unchanged.
- The `meta` renderer now produces valid JSON (the `clips` and `draw_calls` keys were unquoted).
- TikZ renderer: coordinates, line widths, dash lengths and font sizes are now in big points (`bp`, 1/72 in) instead of TeX points, so output is no longer 0.4% too small; stroke alpha is written as `draw opacity` (was `fill opacity`); negative text rotation is kept; paths with `rule = "evenodd"` use `even odd rule`; dash lengths scale with the line width, as in the SVG renderers; `\textasciitilde{}`, `\textasciicircum{}` and `\textbackslash{}` are terminated so they no longer swallow the following space or letters. R's default round caps and joins are set once on the picture, so lines no longer carry per-draw `line cap`/`line join` options for the default.
- Rotated rasters are now rotated about their bottom-left corner, as in R's own devices, instead of the top-left corner (SVG and Cairo renderers). JSON rasters keep `x`, `y` at the top-left corner; their `rot` is about (`x`, `y + h`).
- Text is now drawn in the font its metrics were measured with. The font family written to the output (SVG, JSON and the font selected by the Cairo renderers) was taken from default aliases (`sans` = Arial, `serif` = Times, `mono` = Courier) while string widths came from the font systemfonts matched for the family, so on Windows `mono` text was drawn in Arial with Courier New metrics, and on Linux all text was drawn in a different family than measured. The output now names the matched font's family, and SVG adds the CSS generic family as a fallback (for example `font-family: Courier New, monospace`). Fonts given in `system_fonts` are now also used for the metrics.
- Characters the selected font does not have (CJK, symbols, emoji) are now measured with the fallback font systemfonts picks, and the Cairo renderers draw them with it instead of empty boxes. Combining marks, variation selectors and emoji joined with ZWJ stay with the character before them. Characters a font has, including fonts loaded from files with `user_fonts`, are never replaced. Invalid UTF-8 bytes in text are replaced by U+FFFD before measuring and drawing, so every renderer gets valid UTF-8.
- Recorded draw calls now take over their point lists, rasters and strings instead of copying them, and a batch of draw calls is moved into an empty page instead of being copied. Recording a 1e7 point line peaks about 160 MB lower, and a 1e6 point scatter plot uses about 7 MB less.
- Text is recorded about 2.4 times faster: glyph metrics (used by the graphics engine to center every label vertically) are cached per font, size and character, also for characters drawn with a fallback font, and a label the graphics engine just measured is not measured again when it is drawn. Metrics and output are unchanged.
- SVG renderers (`svg`, `svgp`, `svgz`, `svgzp`): consecutive shapes with the same style are written as one `<g>` that carries the style, with only the geometry on each shape. Output of large scatter plots is 40% to 56% smaller for `svg` and about 70% smaller for `svgp`, and renders 25% to 60% faster; the drawn output is unchanged. In `svg` output a group's classes (`iw`, `is`, `if`, ...) make its shapes inherit exactly the properties the group sets, through stylesheet rules that outrank rules for element types, so page CSS and `extra_css` affect grouped shapes as they affect shapes with their own style.
- `ugd_save()` writes the rendered plot straight to the file instead of going through an R string (connections are written as before), which makes saving large plots 1.5 to 6 times faster, saves memory and lifts the 2 GB limit of R strings (saving a 1e7 point scatter plot as JSON on Windows did not finish within 40 minutes before and takes 12 seconds now). Text formats now have `\n` line endings on all platforms (on Windows they were written with `\r\n`). `ugd_render()` makes one copy less of text output, and the `json` renderer formats colors and line styles in place instead of through temporary strings; its output is unchanged.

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
