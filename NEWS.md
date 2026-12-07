# unigd (development version)

## Breaking changes

- Requires R >= 4.3.0 (unigd now uses C++17), 'systemfonts' >= 1.3.3 and 'cpp11' >= 0.5.4.
- `json` renderer: colours keep their alpha and are written as `#RRGGBBAA` when not opaque (#63).
- SVG output writes shorter numbers (`720` instead of `720.00`, `.75` instead of `0.75`) (#80).
- Text output from `ugd_save()` has `\n` line endings on all platforms (#65).
- `json` renderer: rects have a `fill`, paths a `rule` and rasters `interpolate`; `lmitre` is no longer truncated to an integer (#63).
- TikZ output is in big points (bp) instead of TeX points (#63).
- Portable SVG IDs end in 12 random hex digits instead of a UUID (#80).
- `ugd_render()` and `ugd_save()` no longer print the plot ID when given one (#59).
- C API: of the vendored 'fmt' headers only `core.h`, `base.h`, `format.h`, `format-inl.h` and `compile.h` are installed, and `unigd_api.h` no longer includes `Rinternals.h` or defines `R_NO_REMAP` (#86).
- `ugd_test_pattern()` is no longer exported.
<!-- Rename the heading to "# unigd 1.0.0" at release. -->

## New features

- Gradient and pattern fills (#72), clipping paths (#73), masks (#74), groups and compositing operators, and stroked and filled paths (#75) (unigd#1).
- Glyph runs (`grid::grid.glyph()`) (#77) and variable fonts (#78) (unigd#1).
- `ugd()` gains `web_fonts` to add web fonts to SVG output (#69, httpgd#138). `ugd_web_fonts_css()` returns the same CSS for pages that inline portable SVGs (#70).
- The `meta` renderer reports plot stats: counts of what a plot draws (#82).
- Characters missing from the selected font are drawn with the fallback font 'systemfonts' picks (#63).
- unigd builds and runs in WebAssembly (webR) (#81, #83).

## C API

- `device_render_create_wait()`, `device_plots_remove_wait()` and `device_plots_clear_wait()` wait at most a given time for R's main thread and report when R is busy (API revision 1, #64, httpgd#144).
- `device_plot_stats()` returns the plot stats of a stored plot without waiting for R (API revision 2, #82).
- `unigd_api_v1_revision()` tells clients which revision the installed unigd has.
- Calls fail instead of blocking while the device closes, so `dev.off()` no longer deadlocks with an attached client (#59).
- C++ exceptions no longer escape the API, and attaching to a device that is not a unigd device fails (#59).

## Performance

- Plots take about 5 times less memory and record faster (#71).
- PNG and TIFF output of large scatter plots is 8 to 30 times faster (#79).
- TIFF output is written in strips of about 1 MiB, which makes it 30 to 50% faster on Windows. Decoded pixels are unchanged (#89).
- String widths are cached per device, so replays of text-heavy plots (resizing in httpgd) are about 10x faster. Output is unchanged (#90).
- SVG output is smaller: style groups (#65) and compact numbers, clips and IDs (#80).
- `ugd_save()` writes straight to the file, which is faster and lifts the 2 GB limit of R strings (#65).
- Text is recorded about 2.4 times faster (#65).
- Renders no longer wait for a replay at a new size, and clients resizing a plot no longer starve R's main thread (#64, #66, #67).

## Bug fixes

- Replays, removes and `ugd_clear()` act on the unigd device instead of the current device (#59).
- A client asking for a new size while R draws no longer breaks grid and 'ggplot2' code (#59, httpgd#184).
- A replay whose plotting code fails keeps what was drawn, with a warning, as R's own devices do (#64, #66).
- Removing a plot by an invalid index or ID no longer removes the newest plot (#59).
- `reset_par = TRUE` records the parameters of the new device (#59).
- All `ugd_*()` functions accept plain device numbers, and `ugd_render_inline()` and `ugd_save_inline()` close only their own device (#59).
- Text is drawn in the font its metrics were measured with (#63).
- SVG: dash lengths match R's Cairo devices (#63), whitespace in text is kept (#45) and background rectangles use absolute sizes (#51).
- Cairo renderers: even-odd fill rule, degenerate and very large rasters, and errors for invalid sizes (#63).
- Rotated rasters rotate about their bottom-left corner, as in R's own devices (#63).
- TikZ: sizes in big points, stroke opacity, even-odd rule and escaped special characters (#63).
- The `json` renderer always writes valid JSON, and the `meta` renderer no longer writes unquoted keys (#63).
- Fixed a data race in the portable SVG renderers' IDs (#67).
- Fixed compilation on Termux (#52, #53).

## Build

- `configure` rewritten: it checks each library by linking against it, finds libraries with pkg-config, and stops with install hints when libpng or zlib is missing (#54).
- macOS builds use CRAN's static libraries or Homebrew and no longer download libraries at install time (#54).
- Optional features can be turned off with `UNIGD_NO_CAIRO` and `UNIGD_NO_FREETYPE` (#54, #77).
- FreeType is a new optional dependency, used to draw glyph runs in Cairo output (#77).
- libtiff is no longer needed: unigd writes TIFF files itself, so TIFF output is available whenever Cairo is. Decoded pixels and tags are unchanged (#93).
- libdeflate is a new optional dependency (`UNIGD_NO_LIBDEFLATE=1` turns it off). TIFF and SVGZ output use it where available (SVGZ output then takes about 40% less time), else zlib, which makes TIFF files of plots 20 to 45% larger (#93).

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
