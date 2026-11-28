# unigd (development version)

- Fixed leading, trailing and repeated spaces being dropped from text in SVG output, which made labels (e.g. from plotmath or 'latex2exp') look stretched. Text now preserves whitespace like 'svglite' (#45).
- SVG background rectangles now use absolute sizes instead of percentages, which some renderers (e.g. Qt) do not support (#51).
- Fixed compilation on Termux/Android, where `fd_set` was undefined (#52).
- Font resolution (font file, weight, family name and font features) is now cached per font family and face, instead of being looked up for every string metric and text draw call. This reduces overhead in text heavy plots. The vendored 'svglite' font utilities were removed.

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
