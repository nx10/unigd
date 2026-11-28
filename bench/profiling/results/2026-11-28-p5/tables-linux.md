# Draw-list prototypes, Linux container (all tables)

## Retained heap per primitive

Bytes the page holds after the build (counted usable size of every heap block), divided by primitives.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 136.0 | 31.5 | 25.6 | 24.3 |
| scatter_pch1 | 1e+06 | 1,000,025 | 136.0 | 24.4 | 25.1 | 24.1 |
| scatter_pch1 | 1e+07 | 10,000,025 | 136.0 | 24.1 | 25.0 | 24.0 |
| scatter_percol | 1e+05 | 100,025 | 136.0 | 112.3 | 30.2 | 34.1 |
| scatter_percol | 1e+06 | 1,000,025 | 136.0 | 112.1 | 30.0 | 34.1 |
| scatter_percol | 1e+07 | 10,000,025 | 136.0 | 112.0 | 30.0 | 34.1 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 136.0 | 98.1 | 33.4 | 36.1 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 136.0 | 96.5 | 33.1 | 36.1 |
| ggplot_group_sorted | 1e+05 | 100,047 | 136.0 | 37.4 | 25.6 | 24.3 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 136.0 | 25.5 | 25.1 | 24.1 |
| text | 1e+04 | 10,000 | 264.0 | 78.3 | 52.5 | 52.5 |
| text | 1e+05 | 100,000 | 264.0 | 67.7 | 53.1 | 53.1 |
| text | 1e+06 | 1,000,000 | 264.0 | 56.1 | 54.0 | 54.0 |
| lines | 1e+06 | 34 | 470786.6 | 470711.5 | 474464.7 | 474464.7 |
| polylines_many | 1e+03 | 1,026 | 909.6 | 1127.6 | 831.8 | 831.8 |
| polylines_many | 1e+04 | 10,030 | 925.8 | 1151.0 | 824.1 | 824.1 |
| heatmap | 1e+04 | 10,027 | 136.2 | 120.6 | 39.3 | 45.8 |
| heatmap | 1e+05 | 100,199 | 136.0 | 120.5 | 38.0 | 41.3 |
| heatmap | 1e+06 | 1,000,027 | 136.0 | 120.3 | 37.7 | 41.3 |
| heatmap_irregular | 1e+04 | 10,023 | 136.2 | 120.6 | 39.3 | 45.9 |
| heatmap_na | 1e+04 | 8,027 | 136.2 | 129.5 | 40.9 | 49.1 |
| ggplot_tile | 1e+04 | 10,054 | 152.3 | 130.1 | 39.2 | 45.7 |
| stats_heatmap | 1e+04 | 10,892 | 149.4 | 114.3 | 42.2 | 42.2 |

## Peak heap during the build, per primitive

Includes the device buffer (list) and vector growth.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 152.0 | 39.3 | 25.6 | 24.3 |
| scatter_pch1 | 1e+06 | 1,000,025 | 152.0 | 24.8 | 25.1 | 24.1 |
| scatter_pch1 | 1e+07 | 10,000,025 | 152.0 | 24.1 | 25.0 | 24.0 |
| scatter_percol | 1e+05 | 100,025 | 152.0 | 113.1 | 30.2 | 34.1 |
| scatter_percol | 1e+06 | 1,000,025 | 152.0 | 112.1 | 30.0 | 34.1 |
| scatter_percol | 1e+07 | 10,000,025 | 152.0 | 112.0 | 30.0 | 34.1 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 152.0 | 99.8 | 33.4 | 36.1 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 152.0 | 96.5 | 33.1 | 36.1 |
| ggplot_group_sorted | 1e+05 | 100,047 | 152.0 | 41.3 | 25.6 | 24.3 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 152.0 | 25.9 | 25.1 | 24.1 |
| text | 1e+04 | 10,000 | 290.2 | 111.1 | 52.5 | 52.5 |
| text | 1e+05 | 100,000 | 285.0 | 80.8 | 53.1 | 53.1 |
| text | 1e+06 | 1,000,000 | 280.8 | 56.8 | 54.0 | 54.0 |
| lines | 1e+06 | 34 | 470817.6 | 470712.7 | 474464.7 | 474464.7 |
| polylines_many | 1e+03 | 1,026 | 926.0 | 1127.6 | 831.8 | 831.8 |
| polylines_many | 1e+04 | 10,030 | 952.0 | 1151.0 | 824.1 | 824.1 |
| heatmap | 1e+04 | 10,027 | 162.4 | 123.1 | 39.3 | 45.8 |
| heatmap | 1e+05 | 100,199 | 157.0 | 121.1 | 38.0 | 41.3 |
| heatmap | 1e+06 | 1,000,027 | 152.8 | 120.4 | 37.7 | 41.3 |
| heatmap_irregular | 1e+04 | 10,023 | 162.4 | 123.1 | 39.3 | 45.9 |
| heatmap_na | 1e+04 | 8,027 | 152.6 | 145.5 | 40.9 | 49.1 |
| ggplot_tile | 1e+04 | 10,054 | 168.4 | 135.6 | 39.2 | 45.7 |
| stats_heatmap | 1e+04 | 10,892 | 156.7 | 115.1 | 42.2 | 42.2 |

## Peak heap during the build, total

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 14.5 MB | 3.8 MB | 2.4 MB | 2.3 MB |
| scatter_pch1 | 1e+06 | 1,000,025 | 145.0 MB | 23.6 MB | 23.9 MB | 23.0 MB |
| scatter_pch1 | 1e+07 | 10,000,025 | 1.42 GB | 230.3 MB | 238.7 MB | 229.2 MB |
| scatter_percol | 1e+05 | 100,025 | 14.5 MB | 10.8 MB | 2.9 MB | 3.3 MB |
| scatter_percol | 1e+06 | 1,000,025 | 145.0 MB | 106.9 MB | 28.7 MB | 32.5 MB |
| scatter_percol | 1e+07 | 10,000,025 | 1.42 GB | 1.04 GB | 286.5 MB | 324.7 MB |
| ggplot_group_interleaved | 1e+05 | 100,047 | 14.5 MB | 9.5 MB | 3.2 MB | 3.4 MB |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 145.0 MB | 92.1 MB | 31.5 MB | 34.4 MB |
| ggplot_group_sorted | 1e+05 | 100,047 | 14.5 MB | 3.9 MB | 2.4 MB | 2.3 MB |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 145.0 MB | 24.7 MB | 23.9 MB | 23.0 MB |
| text | 1e+04 | 10,000 | 2.8 MB | 1.1 MB | 513 KB | 513 KB |
| text | 1e+05 | 100,000 | 27.2 MB | 7.7 MB | 5.1 MB | 5.1 MB |
| text | 1e+06 | 1,000,000 | 267.8 MB | 54.2 MB | 51.5 MB | 51.5 MB |
| lines | 1e+06 | 34 | 15.3 MB | 15.3 MB | 15.4 MB | 15.4 MB |
| polylines_many | 1e+03 | 1,026 | 928 KB | 1.1 MB | 833 KB | 833 KB |
| polylines_many | 1e+04 | 10,030 | 9.1 MB | 11.0 MB | 7.9 MB | 7.9 MB |
| heatmap | 1e+04 | 10,027 | 1.6 MB | 1.2 MB | 385 KB | 449 KB |
| heatmap | 1e+05 | 100,199 | 15.0 MB | 11.6 MB | 3.6 MB | 3.9 MB |
| heatmap | 1e+06 | 1,000,027 | 145.7 MB | 114.8 MB | 35.9 MB | 39.4 MB |
| heatmap_irregular | 1e+04 | 10,023 | 1.6 MB | 1.2 MB | 385 KB | 449 KB |
| heatmap_na | 1e+04 | 8,027 | 1.2 MB | 1.1 MB | 321 KB | 385 KB |
| ggplot_tile | 1e+04 | 10,054 | 1.6 MB | 1.3 MB | 385 KB | 449 KB |
| stats_heatmap | 1e+04 | 10,892 | 1.6 MB | 1.2 MB | 449 KB | 449 KB |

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
| scatter_pch1 | 1e+05 | 100,025 | 50.6 | 19.4 | 11.8 | 11.8 |
| scatter_pch1 | 1e+06 | 1,000,025 | 61.7 | 32.5 | 11.2 | 12.3 |
| scatter_pch1 | 1e+07 | 10,000,025 | 68.2 | 22.7 | 14.2 | 12.7 |
| scatter_percol | 1e+05 | 100,025 | 51.9 | 53.7 | 15.3 | 17.8 |
| scatter_percol | 1e+06 | 1,000,025 | 61.6 | 55.7 | 20.0 | 23.1 |
| scatter_percol | 1e+07 | 10,000,025 | 61.2 | 88.4 | 33.3 | 24.0 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 49.9 | 59.5 | 16.8 | 22.6 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 48.8 | 56.0 | 17.3 | 25.2 |
| ggplot_group_sorted | 1e+05 | 100,047 | 47.2 | 22.7 | 12.0 | 14.0 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 49.6 | 23.7 | 10.1 | 12.6 |
| text | 1e+04 | 10,000 | 50.6 | 49.7 | 18.4 | 18.8 |
| text | 1e+05 | 100,000 | 94.9 | 54.0 | 23.3 | 21.2 |
| text | 1e+06 | 1,000,000 | 129.4 | 49.2 | 23.1 | 23.4 |
| lines | 1e+06 | 34 | 31918.8 | 30504.1 | 33010.0 | 49369.4 |
| polylines_many | 1e+03 | 1,026 | 88.9 | 155.3 | 115.7 | 59.2 |
| polylines_many | 1e+04 | 10,030 | 127.2 | 178.8 | 93.8 | 102.8 |
| heatmap | 1e+04 | 10,027 | 64.0 | 53.3 | 15.5 | 16.1 |
| heatmap | 1e+05 | 100,199 | 50.0 | 79.1 | 13.9 | 16.0 |
| heatmap | 1e+06 | 1,000,027 | 55.3 | 59.8 | 15.6 | 17.7 |
| heatmap_irregular | 1e+04 | 10,023 | 39.2 | 49.4 | 15.3 | 20.7 |
| heatmap_na | 1e+04 | 8,027 | 28.5 | 67.2 | 16.5 | 27.4 |
| ggplot_tile | 1e+04 | 10,054 | 38.3 | 52.9 | 18.3 | 18.2 |
| stats_heatmap | 1e+04 | 10,892 | 60.6 | 53.0 | 13.4 | 13.9 |

## No-op visit per primitive (ns)

One pass reading the first coordinate of every primitive.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 7.45 | 0.96 | 2.91 | 1.60 |
| scatter_pch1 | 1e+06 | 1,000,025 | 6.56 | 1.34 | 2.90 | 1.53 |
| scatter_pch1 | 1e+07 | 10,000,025 | 7.29 | 1.11 | 3.03 | 1.75 |
| scatter_percol | 1e+05 | 100,025 | 7.38 | 5.86 | 3.79 | 4.70 |
| scatter_percol | 1e+06 | 1,000,025 | 8.92 | 6.95 | 4.02 | 5.07 |
| scatter_percol | 1e+07 | 10,000,025 | 6.76 | 7.41 | 6.21 | 4.62 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 5.71 | 5.85 | 6.40 | 6.62 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 6.63 | 5.31 | 6.64 | 6.80 |
| ggplot_group_sorted | 1e+05 | 100,047 | 5.39 | 0.93 | 2.42 | 1.83 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 7.03 | 1.17 | 2.70 | 1.46 |
| text | 1e+04 | 10,000 | 2.92 | 1.02 | 4.78 | 4.98 |
| text | 1e+05 | 100,000 | 11.14 | 1.11 | 7.95 | 5.74 |
| text | 1e+06 | 1,000,000 | 14.91 | 1.35 | 8.47 | 7.44 |
| lines | 1e+06 | 34 | 20.59 | 5.88 | 17.65 | 20.59 |
| polylines_many | 1e+03 | 1,026 | 4.29 | 7.02 | 15.99 | 12.96 |
| polylines_many | 1e+04 | 10,030 | 10.35 | 18.42 | 21.41 | 25.87 |
| heatmap | 1e+04 | 10,027 | 8.56 | 2.65 | 3.25 | 3.93 |
| heatmap | 1e+05 | 100,199 | 8.05 | 6.82 | 3.80 | 4.45 |
| heatmap | 1e+06 | 1,000,027 | 8.40 | 6.12 | 4.40 | 5.66 |
| heatmap_irregular | 1e+04 | 10,023 | 3.17 | 2.61 | 3.73 | 4.18 |
| heatmap_na | 1e+04 | 8,027 | 2.64 | 3.54 | 3.50 | 4.47 |
| ggplot_tile | 1e+04 | 10,054 | 2.85 | 3.22 | 2.79 | 3.87 |
| stats_heatmap | 1e+04 | 10,892 | 6.90 | 3.15 | 3.66 | 3.57 |

## Full visit per primitive (ns)

One pass that reconstructs every primitive's full style and geometry and hands it to the same out-of-line sink.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 19.24 | 12.59 | 22.89 | 12.72 |
| scatter_pch1 | 1e+06 | 1,000,025 | 19.87 | 16.65 | 22.09 | 13.76 |
| scatter_pch1 | 1e+07 | 10,000,025 | 19.39 | 15.00 | 25.50 | 14.96 |
| scatter_percol | 1e+05 | 100,025 | 19.38 | 23.84 | 23.79 | 24.40 |
| scatter_percol | 1e+06 | 1,000,025 | 24.44 | 24.79 | 23.45 | 24.48 |
| scatter_percol | 1e+07 | 10,000,025 | 21.71 | 25.96 | 32.55 | 24.06 |
| ggplot_group_interleaved | 1e+05 | 100,047 | 17.41 | 21.98 | 25.54 | 22.17 |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 17.95 | 19.96 | 26.78 | 22.09 |
| ggplot_group_sorted | 1e+05 | 100,047 | 16.58 | 13.42 | 21.43 | 16.34 |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 18.98 | 14.77 | 19.84 | 14.29 |
| text | 1e+04 | 10,000 | 20.40 | 20.84 | 42.01 | 46.38 |
| text | 1e+05 | 100,000 | 31.52 | 23.89 | 46.97 | 35.23 |
| text | 1e+06 | 1,000,000 | 42.34 | 25.81 | 46.31 | 42.41 |
| lines | 1e+06 | 34 | 73990.91 | 70117.24 | 64761.15 | 80185.26 |
| polylines_many | 1e+03 | 1,026 | 103.81 | 122.81 | 154.10 | 126.32 |
| polylines_many | 1e+04 | 10,030 | 146.03 | 149.67 | 115.35 | 124.33 |
| heatmap | 1e+04 | 10,027 | 29.13 | 21.55 | 23.29 | 25.69 |
| heatmap | 1e+05 | 100,199 | 20.11 | 27.04 | 21.57 | 21.66 |
| heatmap | 1e+06 | 1,000,027 | 23.62 | 21.87 | 23.82 | 24.43 |
| heatmap_irregular | 1e+04 | 10,023 | 17.83 | 18.38 | 25.47 | 21.79 |
| heatmap_na | 1e+04 | 8,027 | 15.36 | 21.35 | 25.56 | 27.68 |
| ggplot_tile | 1e+04 | 10,054 | 20.87 | 21.79 | 24.20 | 24.23 |
| stats_heatmap | 1e+04 | 10,892 | 18.37 | 21.96 | 23.94 | 19.90 |

## Runs (same type, clip and full style)

Run count is a property of the plot (identical for every variant, checked); the time is each variant's cost to produce the run list.

| case | n | prims | runs | mean run | longest | in runs >= 64 | list time | batch time | stream time | stream+runs time |
|---|---|---|---|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 7 | 14289.3 | 100,000 | 100% | 1.4 ms | 0 us | 218 us | 1 us |
| scatter_pch1 | 1e+06 | 1,000,025 | 7 | 142860.7 | 1,000,000 | 100% | 12.4 ms | 1 us | 2.5 ms | 18 us |
| scatter_pch1 | 1e+07 | 10,000,025 | 7 | 1428575.0 | 10,000,000 | 100% | 119.7 ms | 3 us | 30.0 ms | 216 us |
| scatter_percol | 1e+05 | 100,025 | 100,006 | 1.0 | 6 | 0% | 1.3 ms | 516 us | 465 us | 598 us |
| scatter_percol | 1e+06 | 1,000,025 | 1,000,006 | 1.0 | 6 | 0% | 16.5 ms | 6.3 ms | 5.1 ms | 5.9 ms |
| scatter_percol | 1e+07 | 10,000,025 | 10,000,005 | 1.0 | 6 | 0% | 141.1 ms | 65.0 ms | 67.1 ms | 57.9 ms |
| ggplot_group_interleaved | 1e+05 | 100,047 | 79,956 | 1.3 | 9 | 0% | 1.1 ms | 391 us | 745 us | 509 us |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 799,887 | 1.3 | 10 | 0% | 11.3 ms | 4.0 ms | 7.5 ms | 5.7 ms |
| ggplot_group_sorted | 1e+05 | 100,047 | 26 | 3848.0 | 20,131 | 100% | 1.0 ms | 0 us | 211 us | 2 us |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 26 | 38463.8 | 200,620 | 100% | 11.7 ms | 1 us | 2.2 ms | 15 us |
| text | 1e+04 | 10,000 | 1 | 10000.0 | 10,000 | 100% | 129 us | 0 us | 46 us | 44 us |
| text | 1e+05 | 100,000 | 1 | 100000.0 | 100,000 | 100% | 2.2 ms | 0 us | 759 us | 497 us |
| text | 1e+06 | 1,000,000 | 1 | 1000000.0 | 1,000,000 | 100% | 31.3 ms | 1 us | 6.9 ms | 7.0 ms |
| lines | 1e+06 | 34 | 7 | 4.9 | 9 | 0% | 1 us | 0 us | 0 us | 1 us |
| polylines_many | 1e+03 | 1,026 | 1,006 | 1.0 | 7 | 0% | 10 us | 2 us | 14 us | 12 us |
| polylines_many | 1e+04 | 10,030 | 10,006 | 1.0 | 8 | 0% | 112 us | 36 us | 126 us | 181 us |
| heatmap | 1e+04 | 10,027 | 9,165 | 1.1 | 7 | 0% | 168 us | 23 us | 45 us | 45 us |
| heatmap | 1e+05 | 100,199 | 91,832 | 1.1 | 7 | 0% | 1.4 ms | 750 us | 451 us | 462 us |
| heatmap | 1e+06 | 1,000,027 | 916,923 | 1.1 | 7 | 0% | 14.8 ms | 4.6 ms | 5.7 ms | 5.5 ms |
| heatmap_irregular | 1e+04 | 10,023 | 9,166 | 1.1 | 6 | 0% | 109 us | 21 us | 52 us | 44 us |
| heatmap_na | 1e+04 | 8,027 | 7,350 | 1.1 | 7 | 0% | 75 us | 20 us | 39 us | 39 us |
| ggplot_tile | 1e+04 | 10,054 | 9,974 | 1.0 | 10 | 0% | 99 us | 26 us | 40 us | 48 us |
| stats_heatmap | 1e+04 | 10,892 | 8,919 | 1.2 | 396 | 8% | 118 us | 23 us | 54 us | 41 us |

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
| scatter_pch1 | 1e+05 | 100,025 | 844 us / 1.5 MB | 148 us / 1.5 MB | 2 us / 65 KB | 3 us / 65 KB |
| scatter_pch1 | 1e+06 | 1,000,025 | 10.1 ms / 15.3 MB | 345 us / 772 KB | 7 us / 70 KB | 4 us / 70 KB |
| scatter_pch1 | 1e+07 | 10,000,025 | 139.9 ms / 152.6 MB | 222 us / 1.5 MB | 104 us / 124 KB | 44 us / 122 KB |
| scatter_percol | 1e+05 | 100,025 | 720 us / 1.5 MB | 41 us / 189 KB | 5 us / 65 KB | 6 us / 65 KB |
| scatter_percol | 1e+06 | 1,000,025 | 9.1 ms / 15.3 MB | 29 us / 70 KB | 11 us / 72 KB | 47 us / 73 KB |
| scatter_percol | 1e+07 | 10,000,025 | 125.4 ms / 152.6 MB | 245 us / 223 KB | 178 us / 136 KB | 231 us / 146 KB |
| ggplot_group_interleaved | 1e+05 | 100,047 | 550 us / 1.5 MB | 57 us / 252 KB | 2 us / 65 KB | 3 us / 65 KB |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 8.2 ms / 15.3 MB | 37 us / 146 KB | 8 us / 72 KB | 26 us / 73 KB |
| ggplot_group_sorted | 1e+05 | 100,047 | 484 us / 1.5 MB | 308 us / 1.1 MB | 2 us / 65 KB | 4 us / 65 KB |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 7.9 ms / 15.3 MB | 289 us / 774 KB | 6 us / 70 KB | 4 us / 70 KB |
| text | 1e+04 | 10,000 | 31 us / 156 KB | 210 us / 728 KB | 2 us / 65 KB | 3 us / 65 KB |
| text | 1e+05 | 100,000 | 1.2 ms / 1.5 MB | 1.2 ms / 2.8 MB | 10 us / 66 KB | 4 us / 66 KB |
| text | 1e+06 | 1,000,000 | 15.8 ms / 15.3 MB | 222 us / 1.4 MB | 26 us / 77 KB | 26 us / 77 KB |
| lines | 1e+06 | 34 | 1 us / 760 B | 1.2 ms / 15.3 MB | 1 us / 65 KB | 2 us / 65 KB |
| polylines_many | 1e+03 | 1,026 | 2 us / 16 KB | 116 us / 1.1 MB | 3 us / 65 KB | 2 us / 65 KB |
| polylines_many | 1e+04 | 10,030 | 45 us / 157 KB | 300 us / 2.0 MB | 2 us / 67 KB | 2 us / 67 KB |
| heatmap | 1e+04 | 10,027 | 107 us / 157 KB | 19 us / 125 KB | 2 us / 65 KB | 1 us / 65 KB |
| heatmap | 1e+05 | 100,199 | 1.0 ms / 1.5 MB | 88 us / 221 KB | 5 us / 65 KB | 8 us / 65 KB |
| heatmap | 1e+06 | 1,000,027 | 11.6 ms / 15.3 MB | 90 us / 455 KB | 19 us / 73 KB | 13 us / 74 KB |
| heatmap_irregular | 1e+04 | 10,023 | 33 us / 157 KB | 17 us / 125 KB | 2 us / 65 KB | 1 us / 65 KB |
| heatmap_na | 1e+04 | 8,027 | 23 us / 126 KB | 65 us / 417 KB | 2 us / 65 KB | 1 us / 65 KB |
| ggplot_tile | 1e+04 | 10,054 | 30 us / 157 KB | 35 us / 228 KB | 2 us / 65 KB | 1 us / 65 KB |
| stats_heatmap | 1e+04 | 10,892 | 61 us / 170 KB | 17 us / 132 KB | 1 us / 65 KB | 2 us / 65 KB |

## Full deep copy (no sharing)

For comparison: what a snapshot costs without sealed sharing.

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 |  | 460 us / 3.0 MB | 652 us / 2.4 MB | 585 us / 2.3 MB |
| scatter_pch1 | 1e+06 | 1,000,025 |  | 9.7 ms / 23.3 MB | 8.4 ms / 23.9 MB | 8.6 ms / 23.0 MB |
| scatter_pch1 | 1e+07 | 10,000,025 |  | 100.1 ms / 229.5 MB | 108.6 ms / 238.7 MB | 97.2 ms / 229.2 MB |
| scatter_percol | 1e+05 | 100,025 |  | 4.6 ms / 10.7 MB | 916 us / 2.9 MB | 1.1 ms / 3.3 MB |
| scatter_percol | 1e+06 | 1,000,025 |  | 52.7 ms / 106.8 MB | 11.9 ms / 28.7 MB | 12.0 ms / 32.5 MB |
| scatter_percol | 1e+07 | 10,000,025 |  | 964.9 ms / 1.04 GB | 307.3 ms / 286.5 MB | 160.9 ms / 324.7 MB |
| ggplot_group_interleaved | 1e+05 | 100,047 |  | 5.1 ms / 9.2 MB | 1.1 ms / 3.2 MB | 957 us / 3.4 MB |
| ggplot_group_interleaved | 1e+06 | 1,000,059 |  | 40.9 ms / 91.9 MB | 11.3 ms / 31.5 MB | 12.0 ms / 34.4 MB |
| ggplot_group_sorted | 1e+05 | 100,047 |  | 995 us / 3.6 MB | 699 us / 2.4 MB | 817 us / 2.3 MB |
| ggplot_group_sorted | 1e+06 | 1,000,059 |  | 8.4 ms / 24.3 MB | 8.5 ms / 23.9 MB | 8.3 ms / 23.0 MB |
| text | 1e+04 | 10,000 |  | 26 us / 728 KB | 18 us / 513 KB | 19 us / 513 KB |
| text | 1e+05 | 100,000 |  | 1.2 ms / 5.9 MB | 580 us / 5.1 MB | 441 us / 5.1 MB |
| text | 1e+06 | 1,000,000 |  | 19.2 ms / 49.1 MB | 20.9 ms / 51.5 MB | 21.0 ms / 51.5 MB |
| lines | 1e+06 | 34 |  | 1.0 ms / 15.3 MB | 1.1 ms / 15.4 MB | 1.7 ms / 15.4 MB |
| polylines_many | 1e+03 | 1,026 |  | 116 us / 1.1 MB | 44 us / 833 KB | 32 us / 833 KB |
| polylines_many | 1e+04 | 10,030 |  | 1.8 ms / 11.0 MB | 561 us / 7.9 MB | 626 us / 7.9 MB |
| heatmap | 1e+04 | 10,027 |  | 175 us / 1.1 MB | 12 us / 385 KB | 14 us / 449 KB |
| heatmap | 1e+05 | 100,199 |  | 4.3 ms / 11.5 MB | 1.0 ms / 3.6 MB | 1.1 ms / 3.9 MB |
| heatmap | 1e+06 | 1,000,027 |  | 41.1 ms / 114.7 MB | 12.3 ms / 35.9 MB | 12.9 ms / 39.4 MB |
| heatmap_irregular | 1e+04 | 10,023 |  | 161 us / 1.1 MB | 14 us / 385 KB | 13 us / 449 KB |
| heatmap_na | 1e+04 | 8,027 |  | 307 us / 942 KB | 10 us / 321 KB | 13 us / 385 KB |
| ggplot_tile | 1e+04 | 10,054 |  | 208 us / 1.2 MB | 15 us / 385 KB | 14 us / 449 KB |
| stats_heatmap | 1e+04 | 10,892 |  | 186 us / 1.2 MB | 97 us / 449 KB | 83 us / 449 KB |

## Destroying the page

| case | n | prims | list | batch | stream | stream+runs |
|---|---|---|---|---|---|---|
| scatter_pch1 | 1e+05 | 100,025 | 2.3 ms | 67 us | 7 us | 8 us |
| scatter_pch1 | 1e+06 | 1,000,025 | 21.6 ms | 812 us | 60 us | 59 us |
| scatter_pch1 | 1e+07 | 10,000,025 | 253.0 ms | 47 us | 763 us | 789 us |
| scatter_percol | 1e+05 | 100,025 | 2.1 ms | 1.9 ms | 7 us | 8 us |
| scatter_percol | 1e+06 | 1,000,025 | 24.7 ms | 18.5 ms | 114 us | 711 us |
| scatter_percol | 1e+07 | 10,000,025 | 202.6 ms | 236.8 ms | 13.3 ms | 7.6 ms |
| ggplot_group_interleaved | 1e+05 | 100,047 | 2.0 ms | 1.8 ms | 7 us | 4 us |
| ggplot_group_interleaved | 1e+06 | 1,000,059 | 19.8 ms | 15.7 ms | 75 us | 519 us |
| ggplot_group_sorted | 1e+05 | 100,047 | 1.7 ms | 85 us | 6 us | 24 us |
| ggplot_group_sorted | 1e+06 | 1,000,059 | 20.6 ms | 746 us | 59 us | 48 us |
| text | 1e+04 | 10,000 | 160 us | 49 us | 0 us | 0 us |
| text | 1e+05 | 100,000 | 3.2 ms | 574 us | 9 us | 5 us |
| text | 1e+06 | 1,000,000 | 42.0 ms | 1.7 ms | 191 us | 156 us |
| lines | 1e+06 | 34 | 1 us | 0 us | 0 us | 0 us |
| polylines_many | 1e+03 | 1,026 | 31 us | 56 us | 1 us | 1 us |
| polylines_many | 1e+04 | 10,030 | 388 us | 915 us | 7 us | 8 us |
| heatmap | 1e+04 | 10,027 | 389 us | 138 us | 0 us | 0 us |
| heatmap | 1e+05 | 100,199 | 2.2 ms | 2.3 ms | 5 us | 6 us |
| heatmap | 1e+06 | 1,000,027 | 24.6 ms | 18.0 ms | 101 us | 95 us |
| heatmap_irregular | 1e+04 | 10,023 | 200 us | 125 us | 0 us | 0 us |
| heatmap_na | 1e+04 | 8,027 | 130 us | 151 us | 0 us | 0 us |
| ggplot_tile | 1e+04 | 10,054 | 186 us | 167 us | 0 us | 0 us |
| stats_heatmap | 1e+04 | 10,892 | 243 us | 146 us | 0 us | 0 us |

## P5b: heatmap lattices

Candidates: runs of >= 4 consecutive borderless rects with the same clip and line style (fill may differ). Lattice: sizes and positions agree within 1e-6 px and no cell repeats. Exact: every w and h bit-identical.

| case | n | rects in candidates | in lattices | full lattices | size bit-exact | largest grid | max size dev (px) | max pos dev (px) | list detect | batch detect | stream detect | stream+runs detect |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| heatmap | 1e+04 | 10,000 | 10,000 | 10,000 | 0 | 100 x 100 (100% filled) | 1.7e-13 | 4.8e-12 | 906 us | 309 us | 258 us | 339 us |
| heatmap | 1e+05 | 100,172 | 100,172 | 100,172 | 0 | 316 x 317 (100% filled) | 1.7e-13 | 2.8e-12 | 4.8 ms | 5.5 ms | 4.2 ms | 4.5 ms |
| heatmap | 1e+06 | 1,000,000 | 1,000,000 | 1,000,000 | 0 | 1000 x 1000 (100% filled) | 1.7e-13 | 2.2e-11 | 58.0 ms | 45.5 ms | 47.8 ms | 47.9 ms |
| heatmap_irregular | 1e+04 | 10,000 | 0 | 0 | 0 |  | 0.0e+00 | 0.0e+00 | 377 us | 196 us | 209 us | 213 us |
| heatmap_na | 1e+04 | 8,000 | 8,000 | 0 | 0 | 100 x 100 (80% filled) | 1.4e-13 | 1.5e-12 | 277 us | 248 us | 256 us | 275 us |
| ggplot_tile | 1e+04 | 10,000 | 10,000 | 10,000 | 0 | 100 x 100 (100% filled) | 8.5e-14 | 5.0e-12 | 429 us | 346 us | 237 us | 272 us |
| stats_heatmap | 1e+04 | 10,000 | 10,000 | 10,000 | 0 | 100 x 100 (100% filled) | 1.1e-13 | 4.0e-13 | 496 us | 342 us | 409 us | 357 us |

## Cross-variant check

Full-visit checksums, primitive counts and run counts agree for every variant and case.

