# Draw-list prototypes, Windows (all tables)

## Retained heap per primitive

Bytes the page holds after the build (counted usable size of every heap block), divided by primitives.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 136.0 | 31.5 | 25.6 | 24.3 |
| scatter_pch1 | 1e+06 | 1,000,025 | 136.0 | 24.4 | 25.1 | 24.1 |
| scatter_pch1 | 1e+07 | 10,000,025 | 136.0 | 24.1 | 25.0 | 24.0 |
| scatter_percol | 1e+05 | 100,025 | 136.0 | 112.3 | 30.2 | 34.1 |
| scatter_percol | 1e+06 | 1,000,025 | 136.0 | 112.1 | 30.0 | 34.0 |
| scatter_percol | 1e+07 | 10,000,025 | 136.0 | 112.0 | 30.0 | 34.0 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 136.0 | 96.8 | 33.4 | 36.1 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 136.0 | 95.2 | 33.1 | 36.1 |
| ggplot_group_sorted | 1e+05 | 100,047 | 136.0 | 37.4 | 25.6 | 24.3 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 136.0 | 25.5 | 25.1 | 24.1 |
| text | 1e+04 | 10,000 | 264.0 | 78.3 | 52.5 | 52.5 |
| text | 1e+05 | 100,000 | 264.0 | 67.7 | 53.1 | 53.1 |
| text | 1e+06 | 1,000,000 | 264.0 | 56.1 | 54.0 | 54.0 |
| lines | 1e+06 | 34 | 470785.4 | 470705.5 | 474462.9 | 474462.9 |
| polylines_many | 1e+03 | 1,026 | 893.9 | 1096.3 | 831.6 | 831.6 |
| polylines_many | 1e+04 | 10,030 | 909.9 | 1119.0 | 824.0 | 824.0 |
| heatmap | 1e+04 | 10,027 | 128.2 | 113.2 | 39.3 | 45.8 |
| heatmap | 1e+05 | 100,199 | 128.0 | 113.2 | 38.0 | 41.2 |
| heatmap | 1e+06 | 1,000,027 | 128.0 | 112.9 | 37.7 | 41.3 |
| heatmap_irregular | 1e+04 | 10,023 | 128.2 | 113.3 | 39.3 | 45.9 |
| heatmap_na | 1e+04 | 8,027 | 128.2 | 122.1 | 40.9 | 49.1 |
| ggplot_tile | 1e+04 | 10,054 | 144.3 | 122.2 | 39.2 | 45.7 |
| stats_heatmap | 1e+04 | 10,892 | 142.1 | 107.8 | 42.2 | 42.2 |

## Peak heap during the build, per primitive

Includes the device buffer (list) and vector growth.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 152.0 | 39.3 | 25.6 | 24.3 |
| scatter_pch1 | 1e+06 | 1,000,025 | 152.0 | 24.8 | 25.1 | 24.1 |
| scatter_pch1 | 1e+07 | 10,000,025 | 152.0 | 24.1 | 25.0 | 24.0 |
| scatter_percol | 1e+05 | 100,025 | 152.0 | 113.0 | 30.2 | 34.1 |
| scatter_percol | 1e+06 | 1,000,025 | 152.0 | 112.1 | 30.0 | 34.0 |
| scatter_percol | 1e+07 | 10,000,025 | 152.0 | 112.0 | 30.0 | 34.0 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 152.0 | 98.5 | 33.4 | 36.1 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 152.0 | 95.3 | 33.1 | 36.1 |
| ggplot_group_sorted | 1e+05 | 100,047 | 152.0 | 41.3 | 25.6 | 24.3 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 152.0 | 25.9 | 25.1 | 24.1 |
| text | 1e+04 | 10,000 | 290.2 | 111.1 | 52.5 | 52.5 |
| text | 1e+05 | 100,000 | 285.0 | 80.8 | 53.1 | 53.1 |
| text | 1e+06 | 1,000,000 | 280.8 | 56.8 | 54.0 | 54.0 |
| lines | 1e+06 | 34 | 470816.0 | 470706.4 | 474462.9 | 474462.9 |
| polylines_many | 1e+03 | 1,026 | 910.3 | 1096.3 | 831.6 | 831.6 |
| polylines_many | 1e+04 | 10,030 | 936.1 | 1119.0 | 824.0 | 824.0 |
| heatmap | 1e+04 | 10,027 | 154.4 | 116.1 | 39.3 | 45.8 |
| heatmap | 1e+05 | 100,199 | 149.0 | 113.8 | 38.0 | 41.2 |
| heatmap | 1e+06 | 1,000,027 | 144.8 | 113.1 | 37.7 | 41.3 |
| heatmap_irregular | 1e+04 | 10,023 | 154.4 | 116.1 | 39.3 | 45.9 |
| heatmap_na | 1e+04 | 8,027 | 144.6 | 139.3 | 40.9 | 49.1 |
| ggplot_tile | 1e+04 | 10,054 | 160.4 | 128.2 | 39.2 | 45.7 |
| stats_heatmap | 1e+04 | 10,892 | 149.4 | 108.5 | 42.2 | 42.2 |

## Peak heap during the build, total

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 14.5 MB | 3.8 MB | 2.4 MB | 2.3 MB |
| scatter_pch1 | 1e+06 | 1,000,025 | 145.0 MB | 23.6 MB | 23.9 MB | 23.0 MB |
| scatter_pch1 | 1e+07 | 10,000,025 | 1.42 GB | 230.3 MB | 238.7 MB | 229.2 MB |
| scatter_percol | 1e+05 | 100,025 | 14.5 MB | 10.8 MB | 2.9 MB | 3.3 MB |
| scatter_percol | 1e+06 | 1,000,025 | 145.0 MB | 106.9 MB | 28.7 MB | 32.5 MB |
| scatter_percol | 1e+07 | 10,000,025 | 1.42 GB | 1.04 GB | 286.5 MB | 324.7 MB |
| ggplot_group_interleaved | 1e+05 | 100,047 | 14.5 MB | 9.4 MB | 3.2 MB | 3.4 MB |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 145.0 MB | 90.9 MB | 31.5 MB | 34.4 MB |
| ggplot_group_sorted | 1e+05 | 100,047 | 14.5 MB | 3.9 MB | 2.4 MB | 2.3 MB |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 145.0 MB | 24.7 MB | 23.9 MB | 23.0 MB |
| text | 1e+04 | 10,000 | 2.8 MB | 1.1 MB | 513 KB | 513 KB |
| text | 1e+05 | 100,000 | 27.2 MB | 7.7 MB | 5.1 MB | 5.1 MB |
| text | 1e+06 | 1,000,000 | 267.8 MB | 54.2 MB | 51.5 MB | 51.5 MB |
| lines | 1e+06 | 34 | 15.3 MB | 15.3 MB | 15.4 MB | 15.4 MB |
| polylines_many | 1e+03 | 1,026 | 912 KB | 1.1 MB | 833 KB | 833 KB |
| polylines_many | 1e+04 | 10,030 | 9.0 MB | 10.7 MB | 7.9 MB | 7.9 MB |
| heatmap | 1e+04 | 10,027 | 1.5 MB | 1.1 MB | 385 KB | 449 KB |
| heatmap | 1e+05 | 100,199 | 14.2 MB | 10.9 MB | 3.6 MB | 3.9 MB |
| heatmap | 1e+06 | 1,000,027 | 138.1 MB | 107.8 MB | 35.9 MB | 39.4 MB |
| heatmap_irregular | 1e+04 | 10,023 | 1.5 MB | 1.1 MB | 385 KB | 449 KB |
| heatmap_na | 1e+04 | 8,027 | 1.1 MB | 1.1 MB | 321 KB | 385 KB |
| ggplot_tile | 1e+04 | 10,054 | 1.5 MB | 1.2 MB | 385 KB | 449 KB |
| stats_heatmap | 1e+04 | 10,892 | 1.6 MB | 1.1 MB | 449 KB | 449 KB |

## Heap blocks per primitive

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 1.000 | 0.000 | 0.001 | 0.001 |
| scatter_pch1 | 1e+06 | 1,000,025 | 1.000 | 0.000 | 0.001 | 0.001 |
| scatter_pch1 | 1e+07 | 10,000,025 | 1.000 | 0.000 | 0.001 | 0.001 |
| scatter_percol | 1e+05 | 100,025 | 1.000 | 1.000 | 0.001 | 0.001 |
| scatter_percol | 1e+06 | 1,000,025 | 1.000 | 1.000 | 0.001 | 0.001 |
| scatter_percol | 1e+07 | 10,000,025 | 1.000 | 1.000 | 0.001 | 0.001 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 1.000 | 0.800 | 0.001 | 0.001 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 1.000 | 0.800 | 0.001 | 0.001 |
| ggplot_group_sorted | 1e+05 | 100,047 | 1.000 | 0.001 | 0.001 | 0.001 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 1.000 | 0.000 | 0.001 | 0.001 |
| text | 1e+04 | 10,000 | 1.000 | 0.001 | 0.002 | 0.002 |
| text | 1e+05 | 100,000 | 1.000 | 0.000 | 0.002 | 0.002 |
| text | 1e+06 | 1,000,000 | 1.000 | 0.000 | 0.002 | 0.002 |
| lines | 1e+06 | 34 | 1.147 | 0.706 | 0.324 | 0.324 |
| polylines_many | 1e+03 | 1,026 | 1.979 | 2.942 | 0.030 | 0.030 |
| polylines_many | 1e+04 | 10,030 | 1.997 | 2.994 | 0.026 | 0.026 |
| heatmap | 1e+04 | 10,027 | 1.000 | 0.916 | 0.002 | 0.002 |
| heatmap | 1e+05 | 100,199 | 1.000 | 0.917 | 0.001 | 0.001 |
| heatmap | 1e+06 | 1,000,027 | 1.000 | 0.917 | 0.001 | 0.001 |
| heatmap_irregular | 1e+04 | 10,023 | 1.000 | 0.916 | 0.002 | 0.002 |
| heatmap_na | 1e+04 | 8,027 | 1.000 | 0.918 | 0.002 | 0.002 |
| ggplot_tile | 1e+04 | 10,054 | 1.004 | 0.995 | 0.002 | 0.002 |
| stats_heatmap | 1e+04 | 10,892 | 1.000 | 0.820 | 0.002 | 0.002 |

## Append time per primitive (ns)

Replaying the captured device callbacks into an empty page, including clip changes and the final flush.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 108.2 | 32.6 | 17.3 | 18.9 |
| scatter_pch1 | 1e+06 | 1,000,025 | 105.9 | 36.1 | 16.9 | 17.1 |
| scatter_pch1 | 1e+07 | 10,000,025 | 113.3 | 30.8 | 18.6 | 17.4 |
| scatter_percol | 1e+05 | 100,025 | 112.4 | 100.9 | 23.4 | 20.9 |
| scatter_percol | 1e+06 | 1,000,025 | 129.1 | 104.0 | 20.3 | 22.9 |
| scatter_percol | 1e+07 | 10,000,025 | 111.8 | 140.8 | 26.4 | 30.6 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 112.5 | 113.1 | 24.3 | 26.8 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 109.2 | 117.4 | 30.8 | 26.4 |
| ggplot_group_sorted | 1e+05 | 100,047 | 119.2 | 41.4 | 18.0 | 17.9 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 115.7 | 33.6 | 21.4 | 20.3 |
| text | 1e+04 | 10,000 | 166.8 | 76.0 | 35.4 | 29.2 |
| text | 1e+05 | 100,000 | 161.5 | 60.4 | 32.4 | 32.9 |
| text | 1e+06 | 1,000,000 | 177.5 | 52.4 | 37.0 | 33.7 |
| lines | 1e+06 | 34 | 79902.9 | 76094.1 | 81367.6 | 73900.0 |
| polylines_many | 1e+03 | 1,026 | 370.8 | 532.4 | 318.8 | 309.2 |
| polylines_many | 1e+04 | 10,030 | 432.3 | 669.3 | 319.7 | 383.8 |
| heatmap | 1e+04 | 10,027 | 104.0 | 118.5 | 26.4 | 23.7 |
| heatmap | 1e+05 | 100,199 | 107.2 | 137.3 | 24.8 | 25.2 |
| heatmap | 1e+06 | 1,000,027 | 96.8 | 110.1 | 25.6 | 32.0 |
| heatmap_irregular | 1e+04 | 10,023 | 130.5 | 126.9 | 29.5 | 47.7 |
| heatmap_na | 1e+04 | 8,027 | 105.7 | 133.4 | 21.2 | 30.1 |
| ggplot_tile | 1e+04 | 10,054 | 136.8 | 141.5 | 23.6 | 25.4 |
| stats_heatmap | 1e+04 | 10,892 | 106.4 | 126.9 | 24.2 | 21.7 |

## No-op visit per primitive (ns)

One pass reading the first coordinate of every primitive.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 9.52 | 0.89 | 2.56 | 1.62 |
| scatter_pch1 | 1e+06 | 1,000,025 | 8.74 | 0.99 | 2.41 | 1.46 |
| scatter_pch1 | 1e+07 | 10,000,025 | 9.19 | 1.04 | 2.82 | 1.69 |
| scatter_percol | 1e+05 | 100,025 | 8.82 | 6.11 | 3.27 | 3.40 |
| scatter_percol | 1e+06 | 1,000,025 | 12.91 | 6.67 | 2.67 | 3.49 |
| scatter_percol | 1e+07 | 10,000,025 | 9.77 | 6.95 | 3.56 | 4.27 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 9.28 | 7.33 | 4.53 | 4.84 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 9.52 | 7.28 | 5.19 | 5.04 |
| ggplot_group_sorted | 1e+05 | 100,047 | 15.45 | 1.09 | 2.58 | 1.38 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 9.15 | 1.13 | 3.57 | 1.93 |
| text | 1e+04 | 10,000 | 4.91 | 0.90 | 6.96 | 6.62 |
| text | 1e+05 | 100,000 | 10.99 | 1.02 | 7.14 | 5.66 |
| text | 1e+06 | 1,000,000 | 12.75 | 0.96 | 5.74 | 5.94 |
| lines | 1e+06 | 34 | 14.71 | 5.88 | 23.53 | 14.71 |
| polylines_many | 1e+03 | 1,026 | 6.92 | 7.70 | 25.73 | 30.60 |
| polylines_many | 1e+04 | 10,030 | 11.40 | 19.84 | 54.52 | 40.03 |
| heatmap | 1e+04 | 10,027 | 4.41 | 5.43 | 3.25 | 4.23 |
| heatmap | 1e+05 | 100,199 | 9.78 | 10.65 | 3.37 | 4.23 |
| heatmap | 1e+06 | 1,000,027 | 9.14 | 7.80 | 3.60 | 5.41 |
| heatmap_irregular | 1e+04 | 10,023 | 9.18 | 4.24 | 3.14 | 6.88 |
| heatmap_na | 1e+04 | 8,027 | 5.33 | 5.07 | 2.57 | 5.46 |
| ggplot_tile | 1e+04 | 10,054 | 8.15 | 5.44 | 2.75 | 4.94 |
| stats_heatmap | 1e+04 | 10,892 | 3.79 | 6.80 | 3.06 | 3.54 |

## Full visit per primitive (ns)

One pass that reconstructs every primitive's full style and geometry and hands it to the same out-of-line sink.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 30.86 | 12.10 | 19.26 | 16.06 |
| scatter_pch1 | 1e+06 | 1,000,025 | 29.93 | 14.62 | 20.35 | 12.88 |
| scatter_pch1 | 1e+07 | 10,000,025 | 30.02 | 12.55 | 22.81 | 13.64 |
| scatter_percol | 1e+05 | 100,025 | 26.63 | 25.76 | 21.24 | 21.49 |
| scatter_percol | 1e+06 | 1,000,025 | 32.61 | 23.67 | 19.89 | 21.37 |
| scatter_percol | 1e+07 | 10,000,025 | 28.83 | 25.97 | 23.31 | 28.26 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 28.80 | 24.29 | 23.15 | 20.25 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 28.31 | 22.39 | 25.33 | 21.62 |
| ggplot_group_sorted | 1e+05 | 100,047 | 32.31 | 12.95 | 20.98 | 13.25 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 27.45 | 14.95 | 23.23 | 16.41 |
| text | 1e+04 | 10,000 | 26.62 | 18.45 | 23.56 | 24.84 |
| text | 1e+05 | 100,000 | 47.04 | 20.95 | 26.34 | 24.47 |
| text | 1e+06 | 1,000,000 | 51.31 | 21.81 | 26.81 | 25.75 |
| lines | 1e+06 | 34 | 62500.00 | 59376.47 | 65732.35 | 61038.24 |
| polylines_many | 1e+03 | 1,026 | 107.89 | 105.85 | 102.24 | 105.85 |
| polylines_many | 1e+04 | 10,030 | 136.84 | 173.54 | 115.01 | 117.64 |
| heatmap | 1e+04 | 10,027 | 16.36 | 19.13 | 26.89 | 19.69 |
| heatmap | 1e+05 | 100,199 | 31.77 | 30.68 | 22.86 | 20.85 |
| heatmap | 1e+06 | 1,000,027 | 30.12 | 31.15 | 23.95 | 22.20 |
| heatmap_irregular | 1e+04 | 10,023 | 42.11 | 18.61 | 23.01 | 27.11 |
| heatmap_na | 1e+04 | 8,027 | 19.12 | 19.14 | 19.67 | 21.07 |
| ggplot_tile | 1e+04 | 10,054 | 21.39 | 22.19 | 19.60 | 20.45 |
| stats_heatmap | 1e+04 | 10,892 | 15.36 | 21.98 | 19.90 | 18.50 |

## Runs (same type, clip and full style)

Run count is a property of the plot (identical for every variant, checked); the time is each variant's cost to produce the run list.

| case | n | prims | runs | mean run | longest | in runs >= 64 | list time | batch time | stream time | stream+runs time |
|---|---|---|---|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 7 | 14289.3 | 100,000 | 100% | 1.6 ms | 0 us | 170 us | 2 us |
| scatter_pch1 | 1e+06 | 1,000,025 | 7 | 142860.7 | 1,000,000 | 100% | 19.2 ms | 1 us | 2.1 ms | 13 us |
| scatter_pch1 | 1e+07 | 10,000,025 | 7 | 1428575.0 | 10,000,000 | 100% | 188.6 ms | 4 us | 20.1 ms | 138 us |
| scatter_percol | 1e+05 | 100,025 | 100,006 | 1.0 | 6 | 0% | 1.9 ms | 751 us | 404 us | 518 us |
| scatter_percol | 1e+06 | 1,000,025 | 1,000,006 | 1.0 | 6 | 0% | 22.5 ms | 4.6 ms | 3.7 ms | 5.5 ms |
| scatter_percol | 1e+07 | 10,000,025 | 10,000,005 | 1.0 | 6 | 0% | 201.6 ms | 44.5 ms | 43.4 ms | 60.8 ms |
| ggplot_group_interleaved | 1e+05 | 100,047 | 79,956 | 1.3 | 9 | 0% | 1.5 ms | 591 us | 538 us | 446 us |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 799,887 | 1.3 | 10 | 0% | 18.9 ms | 3.8 ms | 6.3 ms | 5.1 ms |
| ggplot_group_sorted | 1e+05 | 100,047 | 26 | 3848.0 | 20,131 | 100% | 1.9 ms | 0 us | 183 us | 2 us |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 26 | 38463.8 | 200,620 | 100% | 19.0 ms | 1 us | 2.6 ms | 17 us |
| text | 1e+04 | 10,000 | 1 | 10000.0 | 10,000 | 100% | 152 us | 0 us | 58 us | 57 us |
| text | 1e+05 | 100,000 | 1 | 100000.0 | 100,000 | 100% | 3.4 ms | 0 us | 601 us | 557 us |
| text | 1e+06 | 1,000,000 | 1 | 1000000.0 | 1,000,000 | 100% | 41.4 ms | 0 us | 5.8 ms | 5.7 ms |
| lines | 1e+06 | 34 | 7 | 4.9 | 9 | 0% | 1 us | 0 us | 1 us | 1 us |
| polylines_many | 1e+03 | 1,026 | 1,006 | 1.0 | 7 | 0% | 10 us | 2 us | 13 us | 13 us |
| polylines_many | 1e+04 | 10,030 | 10,006 | 1.0 | 8 | 0% | 96 us | 37 us | 363 us | 275 us |
| heatmap | 1e+04 | 10,027 | 9,165 | 1.1 | 7 | 0% | 91 us | 16 us | 45 us | 44 us |
| heatmap | 1e+05 | 100,199 | 91,832 | 1.1 | 7 | 0% | 2.2 ms | 568 us | 465 us | 480 us |
| heatmap | 1e+06 | 1,000,027 | 916,923 | 1.1 | 7 | 0% | 21.2 ms | 4.4 ms | 5.3 ms | 5.6 ms |
| heatmap_irregular | 1e+04 | 10,023 | 9,166 | 1.1 | 6 | 0% | 143 us | 17 us | 46 us | 55 us |
| heatmap_na | 1e+04 | 8,027 | 7,350 | 1.1 | 7 | 0% | 77 us | 14 us | 33 us | 47 us |
| ggplot_tile | 1e+04 | 10,054 | 9,974 | 1.0 | 10 | 0% | 116 us | 23 us | 41 us | 62 us |
| stats_heatmap | 1e+04 | 10,892 | 8,919 | 1.2 | 396 | 8% | 96 us | 18 us | 45 us | 43 us |

## Storage units

list: draw calls; batch: batches (runs split at segment limits); stream: 64 KiB chunks.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 100,025 | 8 | 39 | 37 |
| scatter_pch1 | 1e+06 | 1,000,025 | 1,000,025 | 22 | 382 | 367 |
| scatter_pch1 | 1e+07 | 10,000,025 | 10,000,025 | 159 | 3,816 | 3,664 |
| scatter_percol | 1e+05 | 100,025 | 100,025 | 100,006 | 46 | 52 |
| scatter_percol | 1e+06 | 1,000,025 | 1,000,025 | 1,000,006 | 458 | 519 |
| scatter_percol | 1e+07 | 10,000,025 | 10,000,025 | 10,000,005 | 4,579 | 5,190 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 100,047 | 79,957 | 51 | 55 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 1,000,059 | 799,921 | 504 | 550 |
| ggplot_group_sorted | 1e+05 | 100,047 | 100,047 | 27 | 39 | 37 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 1,000,059 | 41 | 382 | 367 |
| text | 1e+04 | 10,000 | 10,000 | 1 | 8 | 8 |
| text | 1e+05 | 100,000 | 100,000 | 2 | 81 | 81 |
| text | 1e+06 | 1,000,000 | 1,000,000 | 16 | 823 | 823 |
| lines | 1e+06 | 34 | 34 | 7 | 3 | 3 |
| polylines_many | 1e+03 | 1,026 | 1,026 | 1,006 | 13 | 13 |
| polylines_many | 1e+04 | 10,030 | 10,030 | 10,006 | 126 | 126 |
| heatmap | 1e+04 | 10,027 | 10,027 | 9,165 | 6 | 7 |
| heatmap | 1e+05 | 100,199 | 100,199 | 91,833 | 58 | 63 |
| heatmap | 1e+06 | 1,000,027 | 1,000,027 | 916,936 | 574 | 629 |
| heatmap_irregular | 1e+04 | 10,023 | 10,023 | 9,166 | 6 | 7 |
| heatmap_na | 1e+04 | 8,027 | 8,027 | 7,350 | 5 | 6 |
| ggplot_tile | 1e+04 | 10,054 | 10,054 | 9,974 | 6 | 7 |
| stats_heatmap | 1e+04 | 10,892 | 10,892 | 8,919 | 7 | 7 |

## Copy-on-write snapshot (Page::clone when a render holds the page)

Time / newly allocated bytes. list copies one shared_ptr per primitive; batch and stream share sealed segments/chunks and copy only the open one.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 1.1 ms / 1.5 MB | 382 us / 1.5 MB | 8 us / 65 KB | 25 us / 65 KB |
| scatter_pch1 | 1e+06 | 1,000,025 | 14.6 ms / 15.3 MB | 111 us / 771 KB | 27 us / 70 KB | 21 us / 70 KB |
| scatter_pch1 | 1e+07 | 10,000,025 | 144.8 ms / 152.6 MB | 552 us / 1.5 MB | 100 us / 124 KB | 61 us / 122 KB |
| scatter_percol | 1e+05 | 100,025 | 1.3 ms / 1.5 MB | 127 us / 189 KB | 30 us / 65 KB | 27 us / 65 KB |
| scatter_percol | 1e+06 | 1,000,025 | 15.4 ms / 15.3 MB | 70 us / 70 KB | 32 us / 72 KB | 51 us / 73 KB |
| scatter_percol | 1e+07 | 10,000,025 | 144.9 ms / 152.6 MB | 793 us / 223 KB | 110 us / 136 KB | 134 us / 146 KB |
| ggplot_group_interleaved | 1e+05 | 100,047 | 1.1 ms / 1.5 MB | 215 us / 249 KB | 22 us / 65 KB | 28 us / 65 KB |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 16.1 ms / 15.3 MB | 148 us / 145 KB | 47 us / 72 KB | 27 us / 73 KB |
| ggplot_group_sorted | 1e+05 | 100,047 | 1.3 ms / 1.5 MB | 265 us / 1.1 MB | 12 us / 65 KB | 20 us / 65 KB |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 15.3 ms / 15.3 MB | 247 us / 773 KB | 32 us / 70 KB | 40 us / 70 KB |
| text | 1e+04 | 10,000 | 94 us / 156 KB | 154 us / 727 KB | 40 us / 65 KB | 23 us / 65 KB |
| text | 1e+05 | 100,000 | 1.8 ms / 1.5 MB | 692 us / 2.8 MB | 28 us / 66 KB | 28 us / 66 KB |
| text | 1e+06 | 1,000,000 | 17.0 ms / 15.3 MB | 378 us / 1.4 MB | 42 us / 77 KB | 44 us / 77 KB |
| lines | 1e+06 | 34 | 2 us / 744 B | 2.5 ms / 15.3 MB | 9 us / 65 KB | 8 us / 65 KB |
| polylines_many | 1e+03 | 1,026 | 12 us / 16 KB | 414 us / 1.1 MB | 17 us / 65 KB | 15 us / 65 KB |
| polylines_many | 1e+04 | 10,030 | 82 us / 157 KB | 975 us / 1.9 MB | 8 us / 66 KB | 13 us / 66 KB |
| heatmap | 1e+04 | 10,027 | 113 us / 157 KB | 70 us / 118 KB | 23 us / 65 KB | 13 us / 65 KB |
| heatmap | 1e+05 | 100,199 | 1.5 ms / 1.5 MB | 208 us / 208 KB | 6 us / 65 KB | 14 us / 65 KB |
| heatmap | 1e+06 | 1,000,027 | 15.3 ms / 15.3 MB | 259 us / 427 KB | 22 us / 73 KB | 18 us / 74 KB |
| heatmap_irregular | 1e+04 | 10,023 | 165 us / 157 KB | 66 us / 118 KB | 22 us / 65 KB | 16 us / 65 KB |
| heatmap_na | 1e+04 | 8,027 | 92 us / 126 KB | 260 us / 392 KB | 17 us / 65 KB | 4 us / 65 KB |
| ggplot_tile | 1e+04 | 10,054 | 146 us / 157 KB | 145 us / 214 KB | 6 us / 65 KB | 15 us / 65 KB |
| stats_heatmap | 1e+04 | 10,892 | 139 us / 170 KB | 85 us / 126 KB | 3 us / 65 KB | 20 us / 65 KB |

## Full deep copy (no sharing)

For comparison: what a snapshot costs without sealed sharing.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 |  | 541 us / 3.0 MB | 1.1 ms / 2.4 MB | 1.4 ms / 2.3 MB |
| scatter_pch1 | 1e+06 | 1,000,025 |  | 6.3 ms / 23.3 MB | 10.8 ms / 23.9 MB | 10.5 ms / 23.0 MB |
| scatter_pch1 | 1e+07 | 10,000,025 |  | 54.4 ms / 229.5 MB | 110.2 ms / 238.7 MB | 109.4 ms / 229.2 MB |
| scatter_percol | 1e+05 | 100,025 |  | 7.3 ms / 10.7 MB | 1.3 ms / 2.9 MB | 1.2 ms / 3.3 MB |
| scatter_percol | 1e+06 | 1,000,025 |  | 74.9 ms / 106.8 MB | 12.4 ms / 28.6 MB | 15.1 ms / 32.5 MB |
| scatter_percol | 1e+07 | 10,000,025 |  | 1.15 s / 1.04 GB | 156.8 ms / 286.4 MB | 170.0 ms / 324.7 MB |
| ggplot_group_interleaved | 1e+05 | 100,047 |  | 7.7 ms / 9.1 MB | 2.1 ms / 3.2 MB | 1.4 ms / 3.4 MB |
| ggplot_group_interleaved | 1e+06 | 1,000,059 |  | 66.3 ms / 90.7 MB | 19.2 ms / 31.5 MB | 15.6 ms / 34.4 MB |
| ggplot_group_sorted | 1e+05 | 100,047 |  | 1.1 ms / 3.6 MB | 1.2 ms / 2.4 MB | 973 us / 2.3 MB |
| ggplot_group_sorted | 1e+06 | 1,000,059 |  | 6.1 ms / 24.3 MB | 14.7 ms / 23.9 MB | 12.8 ms / 23.0 MB |
| text | 1e+04 | 10,000 |  | 29 us / 727 KB | 201 us / 513 KB | 180 us / 513 KB |
| text | 1e+05 | 100,000 |  | 1.1 ms / 5.9 MB | 2.3 ms / 5.1 MB | 2.2 ms / 5.1 MB |
| text | 1e+06 | 1,000,000 |  | 9.8 ms / 49.1 MB | 23.0 ms / 51.5 MB | 23.2 ms / 51.5 MB |
| lines | 1e+06 | 34 |  | 2.5 ms / 15.3 MB | 2.8 ms / 15.4 MB | 2.8 ms / 15.4 MB |
| polylines_many | 1e+03 | 1,026 |  | 436 us / 1.1 MB | 293 us / 833 KB | 283 us / 833 KB |
| polylines_many | 1e+04 | 10,030 |  | 6.0 ms / 10.7 MB | 3.4 ms / 7.9 MB | 3.4 ms / 7.9 MB |
| heatmap | 1e+04 | 10,027 |  | 704 us / 1.1 MB | 243 us / 385 KB | 159 us / 449 KB |
| heatmap | 1e+05 | 100,199 |  | 12.0 ms / 10.8 MB | 1.5 ms / 3.6 MB | 1.7 ms / 3.9 MB |
| heatmap | 1e+06 | 1,000,027 |  | 79.4 ms / 107.7 MB | 20.4 ms / 35.9 MB | 19.0 ms / 39.3 MB |
| heatmap_irregular | 1e+04 | 10,023 |  | 613 us / 1.1 MB | 166 us / 385 KB | 205 us / 449 KB |
| heatmap_na | 1e+04 | 8,027 |  | 564 us / 885 KB | 93 us / 321 KB | 129 us / 385 KB |
| ggplot_tile | 1e+04 | 10,054 |  | 762 us / 1.1 MB | 158 us / 385 KB | 144 us / 449 KB |
| stats_heatmap | 1e+04 | 10,892 |  | 640 us / 1.1 MB | 153 us / 449 KB | 164 us / 449 KB |

## Destroying the page

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 6.2 ms | 138 us | 319 us | 297 us |
| scatter_pch1 | 1e+06 | 1,000,025 | 60.5 ms | 1.6 ms | 2.4 ms | 2.1 ms |
| scatter_pch1 | 1e+07 | 10,000,025 | 570.4 ms | 11.1 ms | 26.1 ms | 20.0 ms |
| scatter_percol | 1e+05 | 100,025 | 5.1 ms | 4.2 ms | 377 us | 366 us |
| scatter_percol | 1e+06 | 1,000,025 | 60.7 ms | 39.2 ms | 2.5 ms | 2.9 ms |
| scatter_percol | 1e+07 | 10,000,025 | 555.3 ms | 638.9 ms | 24.8 ms | 31.8 ms |
| ggplot_group_interleaved | 1e+05 | 100,047 | 4.2 ms | 4.3 ms | 392 us | 420 us |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 55.3 ms | 38.7 ms | 4.4 ms | 3.3 ms |
| ggplot_group_sorted | 1e+05 | 100,047 | 7.2 ms | 258 us | 344 us | 294 us |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 52.7 ms | 1.4 ms | 2.6 ms | 3.0 ms |
| text | 1e+04 | 10,000 | 506 us | 143 us | 65 us | 64 us |
| text | 1e+05 | 100,000 | 7.7 ms | 343 us | 594 us | 565 us |
| text | 1e+06 | 1,000,000 | 81.0 ms | 2.7 ms | 4.5 ms | 4.7 ms |
| lines | 1e+06 | 34 | 553 us | 512 us | 523 us | 517 us |
| polylines_many | 1e+03 | 1,026 | 141 us | 181 us | 91 us | 102 us |
| polylines_many | 1e+04 | 10,030 | 1.9 ms | 3.5 ms | 762 us | 809 us |
| heatmap | 1e+04 | 10,027 | 378 us | 432 us | 43 us | 64 us |
| heatmap | 1e+05 | 100,199 | 5.4 ms | 6.1 ms | 458 us | 457 us |
| heatmap | 1e+06 | 1,000,027 | 54.3 ms | 43.9 ms | 3.5 ms | 3.8 ms |
| heatmap_irregular | 1e+04 | 10,023 | 546 us | 360 us | 48 us | 65 us |
| heatmap_na | 1e+04 | 8,027 | 325 us | 296 us | 40 us | 44 us |
| ggplot_tile | 1e+04 | 10,054 | 494 us | 433 us | 43 us | 62 us |
| stats_heatmap | 1e+04 | 10,892 | 369 us | 383 us | 54 us | 57 us |

## P5b: heatmap lattices

Candidates: runs of >= 4 consecutive borderless rects with the same clip and line style (fill may differ). Lattice: sizes and positions agree within 1e-6 px and no cell repeats. Exact: every w and h bit-identical.

| case | n | rects in candidates | in lattices | full lattices | size bit-exact | largest grid | max size dev (px) | max pos dev (px) | list detect | batch detect | stream detect | stream+runs detect |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| heatmap | 1e+04 | 10,000 | 10,000 | 10,000 | 0 | 100 x 100 (100% filled) | 1.7e-13 | 4.8e-12 | 690 us | 726 us | 849 us | 678 us |
| heatmap | 1e+05 | 100,172 | 100,172 | 100,172 | 0 | 316 x 317 (100% filled) | 1.7e-13 | 2.8e-12 | 6.8 ms | 8.2 ms | 5.6 ms | 5.4 ms |
| heatmap | 1e+06 | 1,000,000 | 1,000,000 | 1,000,000 | 0 | 1000 x 1000 (100% filled) | 1.7e-13 | 2.2e-11 | 64.3 ms | 59.5 ms | 51.4 ms | 54.8 ms |
| heatmap_irregular | 1e+04 | 10,000 | 0 | 0 | 0 |  | 0.0e+00 | 0.0e+00 | 769 us | 602 us | 587 us | 720 us |
| heatmap_na | 1e+04 | 8,000 | 8,000 | 0 | 0 | 100 x 100 (80% filled) | 1.4e-13 | 1.5e-12 | 416 us | 547 us | 425 us | 497 us |
| ggplot_tile | 1e+04 | 10,000 | 10,000 | 10,000 | 0 | 100 x 100 (100% filled) | 8.5e-14 | 5.0e-12 | 696 us | 772 us | 546 us | 654 us |
| stats_heatmap | 1e+04 | 10,000 | 10,000 | 10,000 | 0 | 100 x 100 (100% filled) | 1.1e-13 | 4.0e-13 | 687 us | 668 us | 537 us | 587 us |

## Cross-variant check

Full-visit checksums, primitive counts and run counts agree for every variant and case.

