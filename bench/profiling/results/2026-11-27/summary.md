## Engine baseline and draw-list construction (median seconds)

| case | n | void_dev | frame only | pdf(NULL) | ugd() construct | unigd share | dev.off() | draw calls | mem delta | B/call |
|---|---|---|---|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+04 | 1.73 ms | 0.56 ms | 1.98 ms | 4.78 ms | 3.06 ms | 0.30 ms |     10,029 | 2.2 MB | 225 |
| scatter_pch1 | 1e+05 | 15 ms | 2.04 ms | 14 ms | 17 ms | 2.26 ms | 1.72 ms |    100,025 | 13.7 MB | 144 |
| scatter_pch1 | 1e+06 | 127 ms | 23 ms | 136 ms | 214 ms | 88 ms | 36 ms |  1,000,025 | 125.7 MB | 132 |
| scatter_pch1 | 1e+07 | 1.32 s | 252 ms | 1.25 s | 1.85 s | 534 ms | 300 ms | 10,000,025 | 1082.4 MB | 113 |
| scatter_pch16 | 1e+04 | 1.71 ms | 0.68 ms | 2.00 ms | 3.97 ms | 2.25 ms | 0.20 ms |     10,029 | 2.1 MB | 220 |
| scatter_pch16 | 1e+05 | 13 ms | 2.05 ms | 13 ms | 23 ms | 9.96 ms | 3.56 ms |    100,025 | 13.5 MB | 142 |
| scatter_pch16 | 1e+06 | 129 ms | 22 ms | 133 ms | 203 ms | 74 ms | 35 ms |  1,000,025 | 125.7 MB | 132 |
| scatter_pch16 | 1e+07 | 1.21 s | 216 ms | 1.16 s | 1.78 s | 571 ms | 288 ms | 10,000,025 | 1082.4 MB | 113 |
| ggplot_point | 1e+04 | 57 ms |  | 66 ms | 54 ms | -2.16 ms | 0.39 ms |     10,033 | 1.4 MB | 151 |
| ggplot_point | 1e+05 | 261 ms |  | 254 ms | 281 ms | 20 ms | 3.43 ms |    100,030 | 13.4 MB | 141 |
| ggplot_point | 1e+06 | 2.59 s |  | 2.56 s | 2.73 s | 135 ms | 36 ms |  1,000,042 | 123.8 MB | 130 |
| ggplot_point | 1e+07 | 21.88 s |  | 23.59 s | 22.28 s | 399 ms | 337 ms | 10,000,036 | 1082.5 MB | 114 |
| lines | 1e+04 | 1.52 ms | 0.75 ms | 1.47 ms | 3.10 ms | 1.58 ms | 0.03 ms |         32 | -168 KB | -5376 |
| lines | 1e+05 | 8.86 ms | 2.73 ms | 9.40 ms | 12 ms | 2.94 ms | 0.03 ms |         28 | 7.1 MB | 265216 |
| lines | 1e+06 | 101 ms | 27 ms | 101 ms | 115 ms | 13 ms | 1.61 ms |         34 | -7876 KB | -237207 |
| lines | 1e+07 | 1.08 s | 965 ms | 2.40 s | 2.21 s | 1.13 s | 11 ms |         32 | 229.5 MB | 7519744 |
| text | 1e+03 | 0.78 ms |  | 1.28 ms | 6.35 ms | 5.56 ms | 0.07 ms |      1,000 | 1.2 MB | 1241 |
| text | 1e+04 | 6.36 ms |  | 8.50 ms | 51 ms | 45 ms | 0.38 ms |     10,000 | 2.7 MB | 286 |
| text | 1e+05 | 61 ms |  | 90 ms | 549 ms | 488 ms | 3.82 ms |    100,000 | 19.5 MB | 204 |
| text | 1e+06 | 631 ms |  | 954 ms | 6.17 s | 5.54 s | 38 ms |  1,000,000 | 178.0 MB | 187 |

## Rendering an existing page, per renderer (median seconds / output size)

| case | n | svg | svgz | png | pdf | json | resize replay + svg |
|---|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+04 | 5.81 ms / 698 KB | 14 ms / 75 KB | 132 ms / 213 KB | 258 ms / 325 KB | 16 ms / 1.8 MB | 8.80 ms |
| scatter_pch1 | 1e+05 | 67 ms / 6.8 MB | 145 ms / 736 KB | 1.15 s / 195 KB | 2.64 s / 3.1 MB | 165 ms / 17.6 MB | 79 ms |
| scatter_pch1 | 1e+06 | 633 ms / 67.7 MB | 1.56 s / 7.1 MB | 9.63 s / 153 KB | 27.19 s / 30.5 MB | 1.73 s / 175.5 MB | 840 ms |
| scatter_pch1 | 1e+07 | 6.28 s / 677.1 MB | 13.53 s / 70.3 MB | 94.74 s / 130 KB |  /  | 17.30 s / 1754.8 MB | 9.20 s |
| scatter_pch16 | 1e+04 | 8.83 ms / 962 KB | 17 ms / 80 KB | 55 ms / 126 KB | 194 ms / 325 KB | 15 ms / 1.8 MB | 11 ms |
| scatter_pch16 | 1e+05 | 96 ms / 9.4 MB | 172 ms / 779 KB | 357 ms / 126 KB | 2.07 s / 3.1 MB | 178 ms / 17.6 MB | 120 ms |
| scatter_pch16 | 1e+06 | 905 ms / 93.5 MB | 1.65 s / 7.5 MB | 3.36 s / 99 KB | 20.15 s / 30.5 MB | 1.71 s / 175.5 MB | 1.12 s |
| scatter_pch16 | 1e+07 | 7.57 s / 934.6 MB | 13.60 s / 74.3 MB | 26.73 s / 84 KB |  /  | 14.33 s / 1754.8 MB | 9.41 s |
| ggplot_point | 1e+04 | 9.35 ms / 835 KB | 17 ms / 79 KB | 117 ms / 194 KB | 279 ms / 335 KB | 16 ms / 1.8 MB | 67 ms |
| ggplot_point | 1e+05 | 82 ms / 8.1 MB | 174 ms / 766 KB | 851 ms / 225 KB | 2.87 s / 3.2 MB | 176 ms / 17.6 MB | 400 ms |
| ggplot_point | 1e+06 | 884 ms / 81.1 MB | 1.75 s / 7.4 MB | 8.72 s / 175 KB | 28.22 s / 31.4 MB | 1.71 s / 175.5 MB | 3.46 s |
| ggplot_point | 1e+07 | 7.98 s / 810.6 MB | 15.40 s / 73.2 MB | 77.40 s / 145 KB |  /  | 17.36 s / 1754.8 MB | 30.08 s |
| lines | 1e+04 | 2.26 ms / 142 KB | 16 ms / 52 KB | 32 ms / 46 KB | 36 ms / 77 KB | 2.97 ms / 202 KB | 3.26 ms |
| lines | 1e+05 | 22 ms / 1.3 MB | 161 ms / 383 KB | 123 ms / 45 KB | 349 ms / 567 KB | 27 ms / 1.9 MB | 31 ms |
| lines | 1e+06 | 247 ms / 13.3 MB | 1.16 s / 2.4 MB | 883 ms / 50 KB | 2.04 s / 2.6 MB | 279 ms / 19.0 MB | 333 ms |
| lines | 1e+07 | 4.79 s / 133.1 MB | 10.39 s / 15.9 MB | 20.18 s / 45 KB |  /  | 5.79 s / 190.3 MB | 5.46 s |
| text | 1e+03 | 1.39 ms / 184 KB | 2.50 ms / 13 KB | 28 ms / 173 KB | 8.85 ms / 24 KB | 1.71 ms / 229 KB | 5.40 ms |
| text | 1e+04 | 13 ms / 1.8 MB | 25 ms / 118 KB | 98 ms / 531 KB | 84 ms / 134 KB | 17 ms / 2.2 MB | 59 ms |
| text | 1e+05 | 148 ms / 18.1 MB | 252 ms / 1.1 MB | 421 ms / 21 KB | 837 ms / 1.2 MB | 200 ms / 22.5 MB | 711 ms |
| text | 1e+06 | 1.56 s / 182.0 MB | 2.57 s / 11.4 MB | 4.55 s / 8 KB | 8.86 s / 12.0 MB | 2.10 s / 225.8 MB | 7.47 s |

## End to end, open device + plot + write file + close (median seconds / file size)

| case | n | unigd svg | svglite | unigd png | ragg::agg_png | grDevices::png(cairo) | grDevices::pdf |
|---|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+04 | 16 ms / 708 KB | 68 ms / 718 KB | 141 ms / 213 KB | 118 ms / 206 KB | 134 ms / 213 KB | 253 ms / 576 KB |
| scatter_pch1 | 1e+05 | 129 ms / 6.9 MB | 596 ms / 7.0 MB | 1.04 s / 195 KB | 830 ms / 191 KB | 1.01 s / 195 KB | 2.29 s / 5.6 MB |
| scatter_pch1 | 1e+06 | 1.52 s / 68.7 MB | 6.85 s / 69.6 MB | 10.54 s / 153 KB | 9.29 s / 149 KB | 10.78 s / 153 KB | 26.10 s / 55.6 MB |
| scatter_pch1 | 1e+07 | 12.44 s / 686.6 MB | 55.59 s / 696.2 MB | 86.88 s / 130 KB | 73.30 s / 129 KB | 93.37 s / 130 KB |  /  |
| scatter_pch16 | 1e+04 | 20 ms / 972 KB | 71 ms / 1001 KB | 63 ms / 126 KB | 43 ms / 129 KB | 46 ms / 28 KB | 252 ms / 567 KB |
| scatter_pch16 | 1e+05 | 177 ms / 9.4 MB | 711 ms / 9.7 MB | 362 ms / 126 KB | 226 ms / 132 KB | 228 ms / 27 KB | 2.35 s / 5.5 MB |
| scatter_pch16 | 1e+06 | 1.93 s / 94.4 MB | 6.97 s / 97.3 MB | 3.94 s / 99 KB | 1.84 s / 103 KB | 2.16 s / 22 KB | 25.39 s / 54.6 MB |
| scatter_pch16 | 1e+07 | 15.80 s / 944.1 MB | 60.62 s / 972.8 MB | 30.22 s / 84 KB | 15.87 s / 87 KB | 18.29 s / 19 KB |  /  |
| ggplot_point | 1e+04 | 70 ms / 845 KB | 133 ms / 865 KB | 180 ms / 194 KB | 129 ms / 193 KB | 169 ms / 172 KB | 309 ms / 556 KB |
| ggplot_point | 1e+05 | 436 ms / 8.2 MB | 1.07 s / 8.4 MB | 1.27 s / 225 KB | 779 ms / 238 KB | 1.20 s / 191 KB | 2.87 s / 5.4 MB |
| ggplot_point | 1e+06 | 4.07 s / 82.0 MB | 10.32 s / 83.9 MB | 11.13 s / 175 KB | 7.04 s / 184 KB | 10.48 s / 149 KB | 28.04 s / 53.6 MB |
| ggplot_point | 1e+07 | 35.70 s / 820.2 MB | 101.29 s / 839.2 MB | 91.71 s / 145 KB | 56.55 s / 153 KB | 89.74 s / 123 KB |  /  |
| lines | 1e+04 | 7.15 ms / 142 KB | 35 ms / 142 KB | 36 ms / 46 KB | 28 ms / 37 KB | 35 ms / 46 KB | 27 ms / 57 KB |
| lines | 1e+05 | 46 ms / 1.3 MB | 299 ms / 1.3 MB | 131 ms / 45 KB | 75 ms / 27 KB | 129 ms / 45 KB | 225 ms / 400 KB |
| lines | 1e+06 | 441 ms / 13.3 MB | 3.03 s / 13.3 MB | 1.03 s / 50 KB | 556 ms / 24 KB | 1.04 s / 50 KB | 1.67 s / 2.5 MB |
| lines | 1e+07 | 4.19 s / 133.1 MB | 35.27 s / 133.1 MB | 9.05 s / 45 KB | 8.74 s / 18 KB | 24.75 s / 45 KB |  /  |
| text | 1e+03 | 9.89 ms / 185 KB | 33 ms / 161 KB | 36 ms / 173 KB | 50 ms / 92 KB | 35 ms / 172 KB | 8.09 ms / 14 KB |
| text | 1e+04 | 84 ms / 1.8 MB | 1.28 s / 1.6 MB | 145 ms / 531 KB | 969 ms / 424 KB | 147 ms / 530 KB | 50 ms / 105 KB |
| text | 1e+05 | 925 ms / 18.2 MB | 14.27 s / 15.8 MB | 1.09 s / 21 KB | 9.99 s / 20 KB | 944 ms / 21 KB | 498 ms / 1012 KB |
| text | 1e+06 | 9.56 s / 182.9 MB | 151.13 s / 159.1 MB | 11.32 s / 8 KB | 99.61 s / 8 KB | 10.51 s / 8 KB | 5.28 s / 9.9 MB |

## sizeof / heap footprint per draw call (bytes)

| type | bytes |
|---|---|
| Circle | 88 |
| Clip | 40 |
| DrawCall | 16 |
| gvertex | 16 |
| Line | 88 |
| LineInfo | 40 |
| Path | 120 |
| Polygon | 88 |
| Polyline | 80 |
| Raster | 96 |
| Rect | 96 |
| std_string | 32 |
| std_vector | 24 |
| Text | 176 |
| TextInfo | 96 |

## Synthetic: build/destroy n circles, current vs SoA batch

| n | current build | current destroy | SoA build | SoA destroy | SoA bytes |
|---|---|---|---|---|---|
| 1e+05 | 4.56 ms | 2.73 ms | 0.34 ms | 0.00 ms | 1.0 MB |
| 1e+06 | 64 ms | 34 ms | 3.99 ms | 0.00 ms | 8.0 MB |
| 1e+07 | 1.14 s | 795 ms | 177 ms | 7.53 ms | 128.0 MB |

## Render split (C++ render vs copy to R)

| case | n | svg render | svg std::string copy | svg mkChar | json render | json to R | svgz render | png render | pdf render | visit pass | flat pass |
|---|---|---|---|---|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+04 | 7.41 ms | 0.46 ms | 2.33 ms | 22 ms | 11 ms | 20 ms | 200 ms | 352 ms | 0.13 ms | 0.03 ms |
| scatter_pch1 | 1e+05 | 47 ms | 3.62 ms | 21 ms | 120 ms | 67 ms | 170 ms | 1.18 s | 2.83 s | 1.34 ms | 0.25 ms |
| scatter_pch1 | 1e+06 | 418 ms | 36 ms | 228 ms | 1.31 s | 691 ms | 1.56 s | 10.96 s | 29.95 s | 9.04 ms | 2.36 ms |
| scatter_pch1 | 1e+07 | 4.77 s | 415 ms | 2.12 s | 11.23 s | 6.39 s | 14.88 s | 100.13 s |  | 98 ms | 23 ms |
| scatter_pch16 | 1e+04 | 6.58 ms | 0.40 ms | 2.95 ms | 8.90 ms | 5.56 ms | 18 ms | 54 ms | 215 ms | 0.04 ms | 0.02 ms |
| scatter_pch16 | 1e+05 | 58 ms | 5.06 ms | 29 ms | 108 ms | 64 ms | 175 ms | 385 ms | 2.14 s | 0.62 ms | 0.21 ms |
| scatter_pch16 | 1e+06 | 593 ms | 55 ms | 319 ms | 1.16 s | 720 ms | 1.73 s | 3.54 s | 21.16 s | 9.17 ms | 2.66 ms |
| scatter_pch16 | 1e+07 | 6.10 s | 467 ms | 2.58 s | 9.85 s | 5.85 s | 15.00 s | 31.58 s |  | 95 ms | 20 ms |
| ggplot_point | 1e+04 | 5.66 ms | 0.46 ms | 2.47 ms | 11 ms | 5.88 ms | 17 ms | 116 ms | 304 ms | 0.04 ms | 0.02 ms |
| ggplot_point | 1e+05 | 60 ms | 4.90 ms | 26 ms | 114 ms | 67 ms | 188 ms | 944 ms | 3.04 s | 0.87 ms | 0.24 ms |
| ggplot_point | 1e+06 | 626 ms | 54 ms | 285 ms | 1.20 s | 712 ms | 1.78 s | 8.79 s | 31.41 s | 10.00 ms | 2.63 ms |
| lines | 1e+04 | 2.39 ms | 0.06 ms | 0.40 ms | 2.67 ms | 0.84 ms | 16 ms | 34 ms | 35 ms | 0.00 ms | 0.00 ms |
| lines | 1e+05 | 18 ms | 0.55 ms | 4.21 ms | 22 ms | 7.26 ms | 157 ms | 121 ms | 362 ms | 0.00 ms | 0.00 ms |
| lines | 1e+06 | 181 ms | 7.13 ms | 43 ms | 203 ms | 80 ms | 1.20 s | 934 ms | 2.08 s | 0.00 ms | 0.00 ms |
| lines | 1e+07 | 2.01 s | 87 ms | 462 ms | 2.25 s | 805 ms | 7.98 s | 10.82 s |  | 0.00 ms | 0.00 ms |
| text | 1e+03 | 0.78 ms | 0.12 ms | 0.58 ms | 1.10 ms | 0.77 ms | 2.90 ms | 31 ms | 8.48 ms | 0.01 ms | 0.00 ms |
| text | 1e+04 | 7.50 ms | 1.01 ms | 5.34 ms | 10 ms | 7.87 ms | 25 ms | 103 ms | 89 ms | 0.08 ms | 0.00 ms |
| text | 1e+05 | 78 ms | 11 ms | 63 ms | 122 ms | 91 ms | 282 ms | 503 ms | 869 ms | 0.91 ms | 0.00 ms |
| text | 1e+06 | 783 ms | 142 ms | 713 ms | 1.19 s | 894 ms | 2.72 s | 4.60 s | 8.58 s | 14 ms | 0.00 ms |

## Raster variants on the same page (Cairo image surface, raster only)

| case | n | current | no AA | batched path | stamp (cairo_paint) | stamp (C++ blit) | PNG encode |
|---|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+04 | 114 ms | 50 ms | 169 ms | 13 ms | 2.40 ms | 35 ms |
| scatter_pch1 | 1e+05 | 1.03 s | 382 ms | 3.13 s | 117 ms | 20 ms | 27 ms |
| scatter_pch1 | 1e+06 | 10.51 s | 4.17 s | 119.78 s | 1.32 s | 238 ms | 26 ms |
| scatter_pch1 | 1e+07 |  |  |  |  |  |  |
| scatter_pch16 | 1e+04 | 36 ms | 20 ms | 44 ms | 12 ms | 1.71 ms | 25 ms |
| scatter_pch16 | 1e+05 | 346 ms | 198 ms | 726 ms | 125 ms | 13 ms | 25 ms |
| scatter_pch16 | 1e+06 | 3.73 s | 2.06 s | 22.02 s | 1.27 s | 164 ms | 23 ms |
| scatter_pch16 | 1e+07 |  |  |  |  |  |  |
| ggplot_point | 1e+04 | 92 ms | 51 ms | 111 ms | 13 ms | 2.07 ms | 30 ms |
| ggplot_point | 1e+05 | 847 ms | 456 ms | 1.54 s | 116 ms | 14 ms | 32 ms |
| ggplot_point | 1e+06 | 8.90 s | 4.56 s | 46.65 s | 1.27 s | 135 ms | 29 ms |
| lines | 1e+04 | 14 ms | 3.75 ms | 15 ms | 15 ms | 15 ms | 17 ms |
| lines | 1e+05 | 104 ms | 37 ms | 101 ms | 102 ms | 110 ms | 20 ms |
| lines | 1e+06 | 1.08 s | 229 ms | 973 ms | 961 ms | 1.00 s | 20 ms |
| lines | 1e+07 |  |  |  |  |  |  |
| text | 1e+03 | 3.74 ms | 3.41 ms | 5.00 ms | 3.73 ms | 3.32 ms | 25 ms |
| text | 1e+04 | 42 ms | 42 ms | 43 ms | 46 ms | 45 ms | 60 ms |
| text | 1e+05 | 435 ms | 430 ms | 438 ms | 453 ms | 442 ms | 17 ms |
| text | 1e+06 | 3.90 s | 3.88 s | 4.12 s | 4.22 s | 3.99 s | 15 ms |

## SVG output variants (time / size)

| case | n | current | grouped | one path per run | batch runs |
|---|---|---|---|---|---|
| scatter_pch1 | 1e+04 | 4.80 ms / 698 KB | 3.93 ms / 425 KB | 9.09 ms / 601 KB | 1 |
| scatter_pch1 | 1e+05 | 40 ms / 6.8 MB | 32 ms / 4.1 MB | 68 ms / 5.8 MB | 1 |
| scatter_pch1 | 1e+06 | 460 ms / 67.7 MB | 448 ms / 41.0 MB | 719 ms / 58.2 MB | 1 |
| scatter_pch1 | 1e+07 | 4.35 s / 677.1 MB | 3.88 s / 410.1 MB | 8.49 s / 581.7 MB | 1 |
| scatter_pch16 | 1e+04 | 5.72 ms / 962 KB | 3.68 ms / 425 KB | 7.50 ms / 601 KB | 1 |
| scatter_pch16 | 1e+05 | 58 ms / 9.4 MB | 33 ms / 4.1 MB | 73 ms / 5.8 MB | 1 |
| scatter_pch16 | 1e+06 | 623 ms / 93.5 MB | 394 ms / 41.0 MB | 819 ms / 58.2 MB | 1 |
| scatter_pch16 | 1e+07 | 5.71 s / 934.6 MB | 3.82 s / 410.1 MB | 9.47 s / 581.7 MB | 1 |
| ggplot_point | 1e+04 | 5.96 ms / 835 KB | 3.71 ms / 425 KB | 7.08 ms / 601 KB | 1 |
| ggplot_point | 1e+05 | 55 ms / 8.1 MB | 33 ms / 4.1 MB | 71 ms / 5.8 MB | 1 |
| ggplot_point | 1e+06 | 619 ms / 81.1 MB | 374 ms / 41.0 MB | 794 ms / 58.2 MB | 1 |
| lines | 1e+04 | 1.80 ms / 142 KB | 1.91 ms / 142 KB | 1.72 ms / 142 KB | 0 |
| lines | 1e+05 | 18 ms / 1.3 MB | 17 ms / 1.3 MB | 19 ms / 1.3 MB | 0 |
| lines | 1e+06 | 189 ms / 13.3 MB | 205 ms / 13.3 MB | 207 ms / 13.3 MB | 0 |
| lines | 1e+07 | 1.90 s / 133.1 MB | 1.83 s / 133.1 MB | 1.99 s / 133.1 MB | 0 |
| text | 1e+03 | 0.71 ms / 184 KB | 0.92 ms / 184 KB | 0.81 ms / 184 KB | 0 |
| text | 1e+04 | 6.52 ms / 1.8 MB | 8.49 ms / 1.8 MB | 9.32 ms / 1.8 MB | 0 |
| text | 1e+05 | 76 ms / 18.1 MB | 93 ms / 18.1 MB | 101 ms / 18.1 MB | 0 |
| text | 1e+06 | 736 ms / 182.0 MB | 933 ms / 182.0 MB | 921 ms / 182.0 MB | 0 |

## Text: font resolution and string width per label

| n | resolve_font | strWidth |
|---|---|---|
| 1e+03 | 0.01 ms | 1.13 ms |
| 1e+04 | 0.13 ms | 11 ms |
| 1e+05 | 1.19 ms | 117 ms |
| 1e+06 | 9.99 ms | 1.11 s |

## Browser (headless Chrome), SVG path, median ms

| case | n | variant | img load+decode | img raster | DOM fetch | DOM parse | DOM insert+layout | DOM 2 frames | nodes | bytes |
|---|---|---|---|---|---|---|---|---|---|---|
| ggplot_point | 1e+04 | current | 132 | 53 | 20 | 110 | 42 | 17 | 10055 | 835 KB |
| ggplot_point | 1e+04 | grouped | 101 | 29 | 16 | 61 | 20 | 11 | 10056 | 425 KB |
| ggplot_point | 1e+04 | path | 33 | 105 | 16 | 18 | 3 | 22 | 56 | 601 KB |
| ggplot_point | 1e+05 | current | 1292 | 484 | 129 | 1052 | 175 | 151 | 100051 | 8.1 MB |
| ggplot_point | 1e+05 | grouped | 833 | 256 | 128 | 516 | 165 | 111 | 100052 | 4.1 MB |
| ggplot_point | 1e+05 | path | 309 | 770 | 127 | 191 | 19 | 759 | 52 | 5.8 MB |
| ggplot_point | 1e+06 | current | 13311 | 4067 | 1417 | 10892 | 2986 | 1281 | 1000067 | 81.1 MB |
| ggplot_point | 1e+06 | grouped | 12570 | 2484 | 1177 | 10204 | 3274 | 2142 | 1000068 | 41.0 MB |
| ggplot_point | 1e+06 | path | 3437 | 5 | 1358 | 1539 | 172 | 1 | 68 | 58.2 MB |
| scatter_pch1 | 1e+04 | current | 114 | 35 | 19 | 73 | 18 | 11 | 10056 | 698 KB |
| scatter_pch1 | 1e+04 | grouped | 85 | 26 | 17 | 56 | 22 | 13 | 10057 | 425 KB |
| scatter_pch1 | 1e+04 | path | 44 | 76 | 17 | 15 | 3 | 22 | 57 | 601 KB |
| scatter_pch1 | 1e+05 | current | 1026 | 296 | 115 | 795 | 233 | 105 | 100050 | 6.8 MB |
| scatter_pch1 | 1e+05 | grouped | 796 | 275 | 131 | 553 | 206 | 134 | 100051 | 4.1 MB |
| scatter_pch1 | 1e+05 | path | 337 | 872 | 133 | 180 | 23 | 405 | 51 | 5.8 MB |
| scatter_pch1 | 1e+06 | current | 16710 | 4534 | 1446 | 11757 | 5398 | 2008 | 1000050 | 67.7 MB |
| scatter_pch1 | 1e+06 | grouped | 27805 | 6766 | 1884 | 16627 | 11748 | 4329 | 1000051 | 41.0 MB |
| scatter_pch1 | 1e+06 | path | 3251 | 5 | 2205 | 1522 | 224 | 5 | 51 | 58.2 MB |
| scatter_pch16 | 1e+04 | current | 122 | 32 | 23 | 92 | 22 | 13 | 10056 | 962 KB |
| scatter_pch16 | 1e+04 | grouped | 97 | 28 | 16 | 63 | 18 | 12 | 10057 | 425 KB |
| scatter_pch16 | 1e+04 | path | 40 | 87 | 20 | 15 | 3 | 24 | 57 | 601 KB |
| scatter_pch16 | 1e+05 | current | 1283 | 269 | 140 | 1085 | 252 | 118 | 100050 | 9.4 MB |
| scatter_pch16 | 1e+05 | grouped | 994 | 302 | 160 | 626 | 184 | 119 | 100051 | 4.1 MB |
| scatter_pch16 | 1e+05 | path | 388 | 1351 | 116 | 152 | 17 | 715 | 51 | 5.8 MB |
| scatter_pch16 | 1e+06 | current | 13789 | 2563 | 1305 | 12175 | 3915 | 2003 | 1000050 | 93.5 MB |
| scatter_pch16 | 1e+06 | grouped | 11526 | 3008 | 1274 | 7779 | 5181 | 1280 | 1000051 | 41.0 MB |
| scatter_pch16 | 1e+06 | path | 3674 | 9 | 1358 | 2104 | 219 | 3 | 51 | 58.2 MB |

## Browser client-side rendering (synthetic points), median ms

| n | WebGL first frame | WebGL redraw | payload (f32 xy) | Canvas2D arcs |
|---|---|---|---|---|
| 1e+04 | 11 | 4.6 | 78 KB | 44 |
| 1e+05 | 9 | 4.6 | 781 KB | 354 |
| 1e+06 | 44 | 36.6 | 7.6 MB | 3009 |
| 1e+07 | 303 | 219.5 | 76.3 MB | 27983 |

