## Submission

unigd 1.0.0 is a feature release (see NEWS.md). It needs R >= 4.3.0 and
C++17, R's default, so no standard is requested. The 'C' API that 'httpgd'
uses is unchanged; new functions are only appended.

## Test environments

- Local: Windows 11, R 4.5.2, `R CMD check --as-cran`. LaTeX is not
  installed there, so the PDF manual was built separately with
  `R CMD Rd2pdf` on Ubuntu 26.04 (TeX Live): no errors.
- GitHub Actions: macOS (R release, oldrel-1), Windows (R release), Ubuntu
  (R devel, release, oldrel-1, oldrel-2), Ubuntu without the optional cairo
  and libtiff, and source builds against different sets of system libraries
  (Linux, macOS with CRAN's static libraries and Homebrew, Windows with
  Rtools 4.3 and 4.5).
- R-hub, R-devel unless noted: linux, windows, macos,
  macos-arm64, m1-san, clang-asan, clang-ubsan, gcc-asan, valgrind, rchk,
  clang22 and clang23 (libc++, -O3), ubuntu-clang (clang 23), gcc16,
  nold, donttest, nosuggests; ubuntu-next and lto (R 4.6.2).

## R CMD check results

0 errors | 0 warnings | 0 notes

- On Linux the installed size is reported as INFO (23.7 Mb, libs 22.8 Mb,
  with debug symbols; 11.8 Mb on Windows). It is compiled C++ code: the
  graphics device, the renderers and the header-only 'fmt' library.
- Sanitizers (ASAN, UBSAN, M1-SAN) and rchk report nothing. valgrind reports
  no invalid reads, writes or uses of uninitialised values; it reports one
  small leak inside cairo and fontconfig (from `cairo_select_font_face()`,
  a few hundred bytes per process) and one in 'xml2', which the tests use.
- R-hub's nosuggests run fails only at re-building the vignettes, because
  'rmarkdown' is not installed there. The tests and examples pass without
  the suggested packages.

## Reverse dependencies

'httpgd' is the only reverse dependency. CRAN's httpgd 2.1.4 was checked
against this version (Windows, R 4.5.2, gcc 14, and Ubuntu with clang 23 and
libc++, NOT_CRAN=true for the full tests): Status OK, 0 test failures, no
compiler warnings.
