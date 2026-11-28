# P5: draw-list prototype study

Question: how should the per-page draw list be stored, given that P6 (raster
marker stamping) and P7 (WebGL batches) want runs of same-style primitives?

Verified measurements and inferences are kept apart below. Everything under
"Measured" comes from `p5.csv` of the runs listed in `sysinfo-*.txt`;
everything under "Inferred" is reasoning from the code or from arithmetic and
has not been run.

## Method

1. `p5/capture.R` draws each case on unigd (720 x 576) with the probe build
   and dumps the page's real draw calls (`probe/p5_dump.cpp`).
2. `p5/p5_bench` (standalone C++, `p5/run_p5.R` builds it with R's compiler)
   replays the dump as flat device callbacks into each variant, one process
   per (case, variant), and measures. Heap is counted by replacing global
   `operator new`/`delete` (usable size of every block); it agrees with OS
   commit growth within 1 to 16% (list and batch are at the high end: they
   have one heap block per primitive).
3. Every variant's full visit feeds the same out-of-line sink. Checksums,
   primitive counts and run counts agree for all variants and cases.
4. Median of 5 reps (3 for the 1e7 dumps). Rep-to-rep spread of the
   per-primitive timings is mostly 1.0 to 1.5x; sub-millisecond timings
   (snapshots, run detection on uniform pages) vary more. The conclusions
   below rest on gaps of 3x or more.
5. Windows (Rtools gcc 14.3, UCRT heap) and a Linux container (gcc 15.2,
   glibc) on the same i7-10875H laptop.

Variants (`p5/`):

- **list** (`v1_list.h`): unigd's `Page` from `src/draw_data.h` as shipped,
  one `shared_ptr<const DrawCall>` per primitive, device buffer flushed on
  clip changes as `unigd_device::put()` does.
- **batch** (`v2_batches.h`): SoA same-style batches. A new batch on any
  type, clip or style change; style stored once, fixed-size geometry
  field-major in one block per batch, variable data in a side structure.
  Batches live in segments (64 Ki primitives or 4096 batches); full segments
  are sealed and shared by page copies.
- **stream** (`v3_stream.h`): delta-encoded state stream. `set-col`,
  `set-fill`, `set-lwd`, `set-lty`, `set-lend`, `set-ljoin`, `set-lmitre`,
  `set-clip`, `set-font`, `set-fontsize` only when a value the primitive uses
  changes, then one opcode per primitive with packed f64 geometry. 64 KiB
  chunks; full chunks are sealed and shared by page copies.
- **stream+runs** (same file, `Runs = true`): the stream, but consecutive
  circles, rects or lines with no `set-*` between them extend one record
  (`op, u32 count, geometry...`).

All variants keep f64 geometry, so rendered output can stay byte-identical.

Cases (`cases.R`, `P5_CASES`): `scatter_pch1` (uniform, 1e5 to 1e7),
`scatter_percol` (a different `col` per point), `ggplot_group_*` (5 colour
groups, rows interleaved or sorted by group), `text`, `lines` (one long
polyline), `polylines_many` (matplot, 50 points per series, col and lty
cycle), `heatmap` (`image(useRaster = FALSE)`, 1e4 to 1e6 cells, also added
to `CASES`), and for P5b `heatmap_irregular`, `heatmap_na`, `ggplot_tile`,
`stats_heatmap`.

## Measured

### Key table, n = 1e6 (polylines_many: 1e4 series)

Retained bytes per primitive are from Windows; Linux differs by at most 8 B
(32 B for polylines_many). The other rows are Windows / Linux.

| case | metric | list | batch | stream | stream+runs |
|---|---|---|---|---|---|
| scatter_pch1 | bytes/prim | 136 | 24 | 25 | 24 |
| | append ns/prim | 106 / 62 | 36 / 33 | 17 / 11 | 17 / 12 |
| | full visit ns/prim | 30 / 20 | 15 / 17 | 20 / 22 | 13 / 14 |
| | run detection | 19.2 / 12.4 ms | 1 / 1 us | 2.1 / 2.5 ms | 13 / 18 us |
| | COW snapshot | 14.6 / 10.1 ms, 15.3 MB | 111 / 345 us, 771 KB | 27 / 7 us, 70 KB | 21 / 4 us, 70 KB |
| | destroy | 60.5 / 21.6 ms | 1.6 / 0.8 ms | 2.4 / 0.06 ms | 2.1 / 0.06 ms |
| scatter_percol | bytes/prim | 136 | 112 | 30 | 34 |
| | append ns/prim | 129 / 62 | 104 / 56 | 20 / 20 | 23 / 23 |
| | full visit ns/prim | 33 / 24 | 24 / 25 | 20 / 23 | 21 / 24 |
| | run detection | 22.5 / 16.5 ms | 4.6 / 6.3 ms | 3.7 / 5.1 ms | 5.5 / 5.9 ms |
| | COW snapshot | 15.4 / 9.1 ms, 15.3 MB | 70 / 29 us, 70 KB | 32 / 11 us, 72 KB | 51 / 47 us, 73 KB |
| | destroy | 60.7 / 24.7 ms | 39.2 / 18.5 ms | 2.5 / 0.11 ms | 2.9 / 0.71 ms |
| ggplot_group_interleaved | bytes/prim | 136 | 95 | 33 | 36 |
| | append ns/prim | 109 / 49 | 117 / 56 | 31 / 17 | 26 / 25 |
| | full visit ns/prim | 28 / 18 | 22 / 20 | 25 / 27 | 22 / 22 |
| ggplot_group_sorted | bytes/prim | 136 | 25 | 25 | 24 |
| | append ns/prim | 116 / 50 | 34 / 24 | 21 / 10 | 20 / 13 |
| | full visit ns/prim | 27 / 19 | 15 / 15 | 23 / 20 | 16 / 14 |
| text | bytes/prim | 264 | 56 | 54 | 54 |
| | append ns/prim | 178 / 129 | 52 / 49 | 37 / 23 | 34 / 23 |
| | full visit ns/prim | 51 / 42 | 22 / 26 | 27 / 46 | 26 / 42 |
| | COW snapshot | 17.0 / 15.8 ms, 15.3 MB | 378 / 222 us, 1.4 MB | 42 / 26 us, 77 KB | 44 / 26 us, 77 KB |
| polylines_many | bytes/prim | 910 | 1119 | 824 | 824 |
| | append ns/prim | 432 / 127 | 669 / 179 | 320 / 94 | 384 / 103 |
| heatmap | bytes/prim | 128 | 113 | 38 | 41 |
| | append ns/prim | 97 / 55 | 110 / 60 | 26 / 16 | 32 / 18 |
| | full visit ns/prim | 30 / 24 | 31 / 22 | 24 / 24 | 22 / 24 |
| | COW snapshot | 15.3 / 11.6 ms, 15.3 MB | 259 / 90 us, 427 KB | 22 / 19 us, 73 KB | 18 / 13 us, 74 KB |
| | destroy | 54.3 / 24.6 ms | 43.9 / 18.0 ms | 3.5 / 0.10 ms | 3.8 / 0.10 ms |

At 1e7 uniform points: list 1.36 GB retained (1.42 GB peak during the
build), batch 230 MB, stream 239 MB, stream+runs 229 MB. A COW snapshot of
the list page costs 145 / 140 ms and allocates 153 MB; stream+runs 61 / 44 us
and 122 KB. Destroying the list page takes 570 / 253 ms.

Full tables (every case and size, peak heap, heap blocks, no-op visit,
storage units, deep copies): `tables-windows.md`, `tables-linux.md`.

### Runs (what P6/P7 consume)

Run = maximal sequence of same-type primitives with the same clip and full
style. The count is a property of the plot:

| case (1e6) | runs | mean length | primitives in runs >= 64 |
|---|---|---|---|
| scatter_pch1 | 7 | 142,861 | 100% |
| ggplot_group_sorted | 26 | 38,464 | 100% |
| text | 1 | 1,000,000 | 100% |
| ggplot_group_interleaved | 799,887 | 1.3 | 0% |
| scatter_percol | 1,000,006 | 1.0 | 0% |
| heatmap | 916,923 | 1.1 | 0% |

Producing the run list costs the list variant 11 to 41 ns per primitive. The
batch variant gets it from its batch headers; stream+runs from its record
headers (13 to 18 us at 1e6 on uniform pages). The plain stream scans every
opcode, 2 to 7 ns per primitive. When every primitive has its own style,
every variant touches every primitive: 4 to 8 ns each for batch and the
streams, 11 to 23 ns for the list.

### P5b: heatmap lattices

Candidate: >= 4 consecutive borderless rects with the same clip and line
style; fill may differ. Lattice: sizes and positions agree within 1e-6 px and
no cell repeats.

| case | rects in candidates | in a lattice | full grid | w/h bit-identical | max deviation |
|---|---|---|---|---|---|
| heatmap 1e4 / 1e5 / 1e6 | 10,000 / 100,172 / 1,000,000 | all | all | none | 2.2e-11 px |
| ggplot_tile 1e4 | 10,000 | all | all | none | 5.0e-12 px |
| stats_heatmap 1e4 | 10,000 | all | all | none | 4.0e-13 px |
| heatmap_na 1e4 (20% NA) | 8,000 | all | none (80% of a 100 x 100 grid) | none | 1.5e-12 px |
| heatmap_irregular 1e4 | 10,000 | none | none | none | |

Detection costs 45 to 65 ns per rect at 1e6 in every variant (list 64 / 58
ms, batch 60 / 46, stream 51 / 48, stream+runs 55 / 48). The grid test
dominates; how the rects are reached makes less than 25% difference. Under
batch every heatmap cell is its own batch (fill changes), under the stream
cells are rect opcodes separated by `set-fill`.

## Recommendation

Store pages as the delta-encoded state stream with run records for
fixed-size primitives (stream+runs), in 64 KiB chunks that are sealed and
shared between page copies.

Reasons, from the measurements:

- It is the only variant whose memory does not depend on the style pattern:
  24 to 54 B per primitive for markers, rects and text, against 128 to 264
  for the list. Batch matches it only when styles repeat (uniform scatter,
  sorted groups, text) and falls back to 95 to 120 B, near the list, when
  the style changes per primitive: per-point colour, interleaved groups and
  heatmaps, the last being the P5b target. For many short polylines batch is
  worse than the list (1119 vs 910 B).
- Append (stream+runs) is 3 to 6x faster than the list on Windows and 2 to
  5.5x on Linux for markers, rects and text, and 1.1 to 1.2x for many short
  polylines, where copying the points dominates. Batch loses its advantage
  when styles vary.
- A copy-on-write snapshot is O(open chunk) instead of O(primitives): about
  20 us and 70 KB instead of 15 ms and 15 MB at 1e6, and 60 us / 122 KB
  instead of 145 ms / 153 MB at 1e7. Destroying a page drops from 20 to 81 ms
  to under 5 ms at 1e6.
- Runs come from the record headers; for uniform pages the run list costs
  microseconds.
- Iteration speed does not decide anything: every variant's full-style
  visit is 13 to 51 ns per marker, rect or text. The earlier profile measured
  roughly 420 ns per primitive for SVG rendering and 3.5 to 11 us for Cairo
  circles, so the visit is a few percent of rendering at most.

Stream vs stream+runs: run records save about 1 B per primitive and cut
full-visit time from 20 to 13 ns on uniform pages, but add the 4-byte count
when every run has length 1 (30 to 34 B on `scatter_percol`, 38 to 41 B on
`heatmap`). Inferred: a 1-byte or 2-byte count (runs split at 255 or 65535)
would reduce that overhead to 1 or 2 B.

## Inferred

### P6 and P7

Both are simplest on stream+runs (batch is equally direct, but only on pages
whose styles repeat):

- P6, marker stamping in the Cairo renderer: for each circle-run record the
  decoder state is the style, so stamp once and blit `count` points from the
  packed `x y r` payload. A run with mixed radii needs one stamp per radius;
  in every scatter case captured here the radius is constant (cex is
  scalar). On the list variant P6 needs the 11 to 41 ns per primitive run
  scan first, or a stamp cache keyed by style.
- P7, WebGL batches: each run record is already a contiguous array with one
  style; it maps to one vertex buffer (f64 to f32) and one uniform block.
  The stream format could also be sent to the browser nearly as is and
  decoded in JS.

### Migration cost

From reading `src/`:

- `draw_data.h/.cpp`: new page storage (encoder, chunk store, decoder, font
  and name tables), about 600 to 800 lines. The eight primitive classes can
  stay as decode-time views, with `points`, `nper` and `raster` as spans and
  strings as `string_view`. Renderers only iterate `points` with
  begin/end, so the visit methods keep compiling.
- `unigd_dev.cpp`: the eight draw callbacks and `put()`/`flush_dc_buffer()`,
  about 100 lines. The device-side buffer can go (appends cost 10 to 30 ns)
  or become a local stream fragment.
- `page_store.*`: `add_dc` signature; `Page::clone()` keeps its role but
  shares chunks. About 30 lines.
- Renderers: the five page loops (`RendererCairo::render_page`, the SVG
  `write_draw_calls` template used by svg/svgp/svgz/svgzp, JSON, strings,
  TikZ) become one `for_each(page, visitor, on_clip)` helper. JSON's
  `reserve` and the meta renderer use `dcs.size()` and need a primitive
  count. SVG style grouping looks ahead with indices inside a clip group;
  it needs a copyable decode cursor (chunk, offset, state) or a run-based
  rewrite, about 60 lines. The roughly 60 visit methods in six visitor
  classes stay.
- Tests: the R-level tests (svglite ports, renderers, history) compare
  output and should pass unchanged if output stays byte-identical. A C++
  round-trip test can reuse this study's checksum harness.

Total about 1,000 to 1,500 lines touched, one to two weeks of focused work.

### Risks

- **Memory under copy-on-write.** Measured: a snapshot copies one tail
  chunk and the chunk pointer list, 65 to 150 KB. Inferred: every page has
  a floor of one 64 KiB chunk, so a history of 100 small plots holds about
  6.4 MB; start with a small first chunk (1 to 4 KiB) and grow. A single
  huge record (one 1e6-point polyline, 16 MB) gets its own chunk; if it is
  the tail when a snapshot is taken it is copied whole (batch shows this
  case: 1.2 to 2.5 ms, 15 MB on `lines`). Seal oversized chunks at once.
- **Random access.** No renderer and nothing in the C API indexes the draw
  list: all renderers make forward passes, SVG grouping looks ahead within a
  clip group, meta and JSON need only the count. The bench probes index
  `page.dcs` and would need porting. A stream can not be entered in the
  middle without its state; if hit-testing or partial re-render need that
  later, store a state checkpoint per chunk (about 64 B).
- **Alignment.** The prototype reads fields with `memcpy`, but hands the
  sink `gvertex<double>*` into unaligned bytes for polylines, which is
  undefined behaviour in C++ although it works on x86-64 and ARM64.
  Production should align variable payloads to 8 bytes (up to 7 B per
  polyline or text record) or copy into scratch.
- **Which state a primitive uses.** The encoder must know exactly which gc
  fields each primitive type uses (text: col and font, not lwd; rect: fill
  and line). A wrong table silently changes output; the cross-variant
  checksum here guards against that and should become a migration test.
- **Precision.** All numbers assume f64 geometry. f32 would halve geometry
  (circle record 25 to 13 B) but can change the 2-decimal SVG and JSON
  output.
- **Platform.** The list costs 1.5 to 2.5x more on the Windows heap than
  on glibc (append 106 vs 62 ns, destroy 60 vs 22 ms at 1e6), so Windows
  gains most.
- **Threading.** Unchanged: the R thread is the only writer, sealed chunks
  are immutable, and the tail is copied under the existing `m_write`
  protocol.

### Not covered

The prototypes run outside R. Device callback overhead and R's own drawing
cost (127 ms per 1e6 points for the engine baseline in the 2026-11-27
study) are not included. The list's append of 97 to 129 ns per primitive on
Windows is consistent with the unigd share measured end to end then (88 ns
per point at 1e6).

## Reproduce

```sh
Rscript bench/profiling/probe/build_probe.R . <build_dir> <probe_lib>
Rscript bench/profiling/p5/capture.R <dump_dir> <probe_lib>
Rscript bench/profiling/p5/run_p5.R <dump_dir> <out_dir>
Rscript bench/profiling/p5/summarize_p5.R <out_dir> <title>
```

Linux: the same `run_p5.R` in `rocker/r-ver` with the repository and the
dump directory mounted. The dumps are about 1.3 GB, most of it the two 1e7
scatter cases.
