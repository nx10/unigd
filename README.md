# `unigd` <img src="man/figures/logo.png" align="right" width="25%"/>

<!-- badges: start -->
[![R-CMD-check](https://github.com/nx10/unigd/actions/workflows/R-CMD-check.yaml/badge.svg)](https://github.com/nx10/unigd/actions/workflows/R-CMD-check.yaml)
[![CRAN](https://www.r-pkg.org/badges/version/unigd)](https://CRAN.R-project.org/package=unigd)
![downloads](https://cranlogs.r-pkg.org/badges/grand-total/unigd)
<!-- badges: end -->

A unified R graphics backend. Records plots once and renders them to many formats, at any size.

It powers interactive graphics clients such as [`httpgd`](https://github.com/nx10/httpgd) through a thread-safe C API.

## Features

* Fast and memory-efficient, even with millions of points
* Renders to SVG, PNG, PDF, PostScript, TIFF, TikZ and JSON
* Plot history: re-render, resize or remove any plot by index or ID
* Output in memory or to files
* Supports gradients, patterns, masks, groups and glyphs
* Runs on Linux, macOS, Windows and webR
* Thread-safe C API for package developers

## Installation

Install `unigd` from CRAN:

```R
install.packages("unigd")
```

Or get the latest development version as a binary from R-universe:

```R
install.packages("unigd", repos = c("https://nx10.r-universe.dev", "https://cloud.r-project.org"))
```

Or build it from source on GitHub:

```R
remotes::install_github("nx10/unigd")
```

See [system requirements](https://nx10.dev/unigd/articles/a00_installation.html#system-requirements) for troubleshooting.

## Getting started

See [the guide](https://nx10.dev/unigd/articles/b00_guide.html).

## Contributing

`unigd` is mostly written in C++, but contributions to the tests (in R) and the documentation are just as welcome.

## About &amp; License

GPL (>= 2). Much of the font handling and SVG rendering code is modified code from the excellent [`svglite`](https://github.com/r-lib/svglite) package (GPL >= 2), and parts of the Cairo renderers are derived from R's own Cairo device (GPL >= 2). It also includes [`fmt`](https://github.com/fmtlib/fmt) (MIT). Full copies of these licenses are in [`./inst/licenses`](https://github.com/nx10/unigd/tree/master/inst/licenses).
