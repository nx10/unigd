// Profiling probes for the unigd perf study.
//
// Built only into a scratch copy of the package (see build_probe.R); this file
// is not part of the shipped sources. It reaches into private members of the
// device and page store, so it includes the unigd headers with
// `private`/`protected` redefined. All standard and third-party headers must
// be included before that.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <cpp11/R.hpp>
#include <cpp11/as.hpp>
#include <cpp11/doubles.hpp>
#include <cpp11/integers.hpp>
#include <cpp11/list.hpp>
#include <cpp11/raws.hpp>
#include <cpp11/strings.hpp>

#include <R_ext/GraphicsEngine.h>
#include <R_ext/Rdynload.h>
#include <Rinternals.h>

#include <cairo.h>
#include <compat/optional.hpp>
#include <fmt/format.h>
#include <fmt/ostream.h>
#include <unigd_api_v1.h>

#define private public
#define protected public
#include "renderer_cairo.h"
#include "renderer_svg.h"
#include "renderers.h"
#include "unigd_dev.h"
#undef private
#undef protected

using namespace unigd;
using namespace unigd::renderers;
using clk = std::chrono::steady_clock;

namespace
{
inline double secs(clk::time_point a, clk::time_point b)
{
  return std::chrono::duration<double>(b - a).count();
}

Page& last_page(int devnum)
{
  auto dev = unigd_device::from_device_number(devnum);
  if (!dev)
  {
    cpp11::stop("not a unigd device");
  }
  auto& pages = dev->m_data_store->m_pages;
  if (pages.empty())
  {
    cpp11::stop("no pages");
  }
  return *pages.back();
}

using DcList = std::vector<std::unique_ptr<DrawCall>>;

// Copies of the page's draw calls, for the probes that index them. The
// copies view the page's stream, so they are valid while the page lives.
struct Collect : draw_call_visitor
{
  DcList out;
  void visit(const Rect* t) override { out.emplace_back(new Rect(*t)); }
  void visit(const Text* t) override { out.emplace_back(new Text(*t)); }
  void visit(const Circle* t) override { out.emplace_back(new Circle(*t)); }
  void visit(const Line* t) override { out.emplace_back(new Line(*t)); }
  void visit(const Polyline* t) override { out.emplace_back(new Polyline(*t)); }
  void visit(const Polygon* t) override { out.emplace_back(new Polygon(*t)); }
  void visit(const Path* t) override { out.emplace_back(new Path(*t)); }
  void visit(const Raster* t) override { out.emplace_back(new Raster(*t)); }
};

DcList draw_calls(const Page& page)
{
  Collect c;
  for_each_draw_call(page.dcs, [&](const DrawCall& dc) { dc.visit(&c); });
  return std::move(c.out);
}

bool same_line(const LineInfo& a, const LineInfo& b)
{
  return a.col == b.col && a.lwd == b.lwd && a.lty == b.lty && a.lend == b.lend &&
         a.ljoin == b.ljoin && a.lmitre == b.lmitre;
}

const Circle* as_circle(const DrawCall* dc)
{
  return dynamic_cast<const Circle*>(dc);
}

// A "run" is a maximal sequence of circles with identical clip, style and
// radius: what a run-length batched draw list would store as one batch.
bool same_batch(const Circle* a, const Circle* b)
{
  return a->clip_id == b->clip_id && a->fill == b->fill && a->radius == b->radius &&
         same_line(a->line, b->line);
}

// Batching is order-preserving only when fill and stroke do not interleave
// visibly: no fill, no stroke, or fill and stroke share the color.
bool batch_safe(const Circle* c)
{
  return color::transparent(c->fill) || color::transparent(c->line.col) ||
         c->fill == c->line.col;
}

void svg_style(fmt::memory_buffer& os, const Circle* c)
{
  fmt::format_to(std::back_inserter(os), "stroke-width: {:.2f};", c->line.lwd / 96.0 * 72);
  if (c->line.col != color::rgba(0, 0, 0, 255))
  {
    fmt::format_to(std::back_inserter(os), "stroke: #{:02X}{:02X}{:02X};",
                   color::red(c->line.col), color::green(c->line.col),
                   color::blue(c->line.col));
  }
  if (!color::transparent(c->fill))
  {
    fmt::format_to(std::back_inserter(os), "fill: #{:02X}{:02X}{:02X};",
                   color::red(c->fill), color::green(c->fill), color::blue(c->fill));
  }
}

// Shared page skeleton for the SVG variants; `body` emits one batch run.
template <class EmitRun>
void svg_variant(const Page& page, fmt::memory_buffer& os, EmitRun emit_run)
{
  RendererSVG helper(nullptr);
  helper.m_scale = 1.0;
  // Reuse the exact header/defs of the current renderer by rendering an
  // empty copy of the page and stripping the closing tags.
  {
    Page empty(page.id, page.size);
    empty.fill = page.fill;
    empty.cps = page.cps;
    RendererSVG hdr(nullptr);
    hdr.render(empty, 1.0);
    std::string h(hdr.os.data(), hdr.os.size());
    h.resize(h.size() - std::string("</g>\n</svg>").size());
    os.append(h.data(), h.data() + h.size());
  }
  clip_id_t last_id = page.cps.front().id;
  const DcList dcs = draw_calls(page);
  std::size_t i = 0;
  while (i < dcs.size())
  {
    const DrawCall* dc = dcs[i].get();
    if (dc->clip_id != last_id)
    {
      fmt::format_to(std::back_inserter(os), "</g><g clip-path=\"url(#c{:d})\">\n",
                     dc->clip_id);
      last_id = dc->clip_id;
    }
    const Circle* c = as_circle(dc);
    if (c && batch_safe(c))
    {
      std::size_t j = i + 1;
      while (j < dcs.size())
      {
        const Circle* d = as_circle(dcs[j].get());
        if (!d || !same_batch(c, d)) break;
        ++j;
      }
      emit_run(os, dcs, i, j);
      i = j;
      continue;
    }
    dc->visit(&helper);
    os.append(helper.os.data(), helper.os.data() + helper.os.size());
    helper.os.clear();
    fmt::format_to(std::back_inserter(os), "\n");
    ++i;
  }
  fmt::format_to(std::back_inserter(os), "</g>\n</svg>");
}

void write_file(const std::string& path, const fmt::memory_buffer& os)
{
  if (path.empty()) return;
  std::ofstream f(path, std::ios::binary);
  f.write(os.data(), static_cast<std::streamsize>(os.size()));
}

struct CairoProbe : public RendererCairo
{
  void begin(int w, int h)
  {
    surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cr = cairo_create(surface);
  }
  void end()
  {
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    cr = nullptr;
    surface = nullptr;
  }
  void background(const Page& page)
  {
    if (!color::transparent(page.fill))
    {
      cairo_new_path(cr);
      cairo_rectangle(cr, 0, 0, page.size.x, page.size.y);
      cairo_set_source_rgb(cr, color::red_frac(page.fill), color::green_frac(page.fill),
                           color::blue_frac(page.fill));
      cairo_fill(cr);
    }
  }
  void set_clip(const Page& page, clip_id_t id)
  {
    const auto& cp = *std::find_if(page.cps.begin(), page.cps.end(),
                                   [&](const Clip& c) { return c.id == id; });
    cairo_reset_clip(cr);
    cairo_new_path(cr);
    cairo_rectangle(cr, cp.rect.x, cp.rect.y, cp.rect.width, cp.rect.height);
    cairo_clip(cr);
  }
};

void cairo_rgba(cairo_t* cr, color_t col)
{
  cairo_set_source_rgba(cr, color::red_frac(col), color::green_frac(col),
                        color::blue_frac(col), color::alpha_frac(col));
}

void cairo_line_style(cairo_t* cr, const LineInfo& line)
{
  cairo_set_line_width(cr, (line.lwd > 0.01 ? line.lwd : 0.01) / 96.0 * 72);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
}

// Render one circle marker into a small premultiplied ARGB32 stamp.
struct Stamp
{
  cairo_surface_t* s = nullptr;
  int size = 0;
  double off = 0;
};

Stamp make_stamp(const Circle* c)
{
  Stamp st;
  const double r = c->radius > 0.5 ? c->radius : 0.5;
  const double lw = c->line.lwd / 96.0 * 72;
  st.size = static_cast<int>(std::ceil(2 * (r + lw))) + 2;
  st.off = st.size / 2.0;
  st.s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, st.size, st.size);
  cairo_t* cr = cairo_create(st.s);
  cairo_arc(cr, st.off, st.off, r, 0, 2 * 3.14159265358979323846);
  if (!color::transparent(c->fill))
  {
    cairo_rgba(cr, c->fill);
    cairo_fill_preserve(cr);
  }
  if (!color::transparent(c->line.col))
  {
    cairo_line_style(cr, c->line);
    cairo_rgba(cr, c->line.col);
    cairo_stroke(cr);
  }
  cairo_destroy(cr);
  cairo_surface_flush(st.s);
  return st;
}

// Plain C++ "source over" blit of a premultiplied stamp at integer
// positions, clipped to a rectangle. Lower bound for a dedicated marker path.
void blit(uint32_t* dst, int stride_px, int w, int h, const Stamp& st, int x0, int y0,
          int cx0, int cy0, int cx1, int cy1)
{
  const auto* src = reinterpret_cast<const uint32_t*>(cairo_image_surface_get_data(st.s));
  const int sstride = cairo_image_surface_get_stride(st.s) / 4;
  const int ys = std::max(y0, cy0), ye = std::min(y0 + st.size, std::min(cy1, h));
  const int xs = std::max(x0, cx0), xe = std::min(x0 + st.size, std::min(cx1, w));
  for (int y = ys; y < ye; ++y)
  {
    const uint32_t* srow = src + (y - y0) * sstride - x0;
    uint32_t* drow = dst + y * stride_px;
    for (int x = xs; x < xe; ++x)
    {
      const uint32_t s = srow[x];
      const uint32_t a = s >> 24;
      if (a == 0) continue;
      if (a == 255)
      {
        drow[x] = s;
        continue;
      }
      const uint32_t d = drow[x];
      const uint32_t ia = 255 - a;
      const uint32_t rb = (((d & 0x00FF00FFu) * ia + 0x00800080u) >> 8) & 0x00FF00FFu;
      const uint32_t ag = ((((d >> 8) & 0x00FF00FFu) * ia + 0x00800080u)) & 0xFF00FF00u;
      drow[x] = s + rb + ag;
    }
  }
}

cairo_status_t png_sink(void* closure, const unsigned char* data, unsigned int length)
{
  auto* v = static_cast<std::vector<unsigned char>*>(closure);
  v->insert(v->end(), data, data + length);
  return CAIRO_STATUS_SUCCESS;
}

struct NoopVisitor : public draw_call_visitor
{
  double acc = 0;
  void visit(const Rect* t) override { acc += t->rect.x; }
  void visit(const Text* t) override { acc += t->pos.x; }
  void visit(const Circle* t) override { acc += t->pos.x + t->pos.y; }
  void visit(const Line* t) override { acc += t->orig.x; }
  void visit(const Polyline* t) override { acc += t->points.size(); }
  void visit(const Polygon* t) override { acc += t->points.size(); }
  void visit(const Path* t) override { acc += t->points.size(); }
  void visit(const Raster* t) override { acc += t->rect.x; }
};

}  // namespace

// sizeof() of the draw call types. The real per-call heap footprint is taken
// from process memory growth in stage_bench.R instead: address strides are
// meaningless under the randomized Windows low-fragmentation heap.
[[cpp11::register]] cpp11::writable::doubles perf_sizeof_()
{
  using namespace cpp11::literals;
  return cpp11::writable::doubles(
      {"DrawCall"_nm = static_cast<double>(sizeof(DrawCall)), "LineInfo"_nm = static_cast<double>(sizeof(LineInfo)),
       "TextInfo"_nm = static_cast<double>(sizeof(TextInfo)), "std_string"_nm = static_cast<double>(sizeof(std::string)),
       "std_vector"_nm = static_cast<double>(sizeof(std::vector<int>)), "Circle"_nm = static_cast<double>(sizeof(Circle)),
       "Rect"_nm = static_cast<double>(sizeof(Rect)), "Line"_nm = static_cast<double>(sizeof(Line)), "Text"_nm = static_cast<double>(sizeof(Text)),
       "Polyline"_nm = static_cast<double>(sizeof(Polyline)), "Polygon"_nm = static_cast<double>(sizeof(Polygon)),
       "Path"_nm = static_cast<double>(sizeof(Path)), "Raster"_nm = static_cast<double>(sizeof(Raster)),
       "gvertex"_nm = static_cast<double>(sizeof(gvertex<double>)), "Clip"_nm = static_cast<double>(sizeof(Clip))});
}

// Split of one ugd_render() call: renderer construction, render(), the copy
// into a std::string and the R CHARSXP/RAWSXP conversion, and destruction.
[[cpp11::register]] cpp11::writable::doubles perf_render_split_(int devnum,
                                                                std::string renderer_id)
{
  Page& page = last_page(devnum);
  renderer_map_entry ren;
  if (!find(renderer_id, &ren)) cpp11::stop("unknown renderer");

  auto t0 = clk::now();
  auto r = ren.generator(nullptr);
  auto t1 = clk::now();
  r->render(page, 1.0);
  auto t2 = clk::now();
  const uint8_t* buf;
  size_t size;
  r->get_data(&buf, &size);
  double t_copy = 0, t_r = 0;
  {
    auto t3 = clk::now();
    if (ren.info.text)
    {
      std::string s(buf, buf + size);
      auto t4 = clk::now();
      cpp11::writable::strings out({cpp11::r_string(s)});
      auto t5 = clk::now();
      t_copy = secs(t3, t4);
      t_r = secs(t4, t5);
    }
    else
    {
      cpp11::writable::raws out(buf, buf + size);
      t_r = secs(t3, clk::now());
    }
  }
  auto t6 = clk::now();
  r.reset();
  auto t7 = clk::now();

  using namespace cpp11::literals;
  return cpp11::writable::doubles(
      {"construct"_nm = secs(t0, t1), "render"_nm = secs(t1, t2),
       "copy_std_string"_nm = t_copy, "to_R"_nm = t_r, "destroy"_nm = secs(t6, t7),
       "bytes"_nm = static_cast<double>(size)});
}

// Cost of one pass over the draw list with a no-op visitor (virtual dispatch
// plus pointer chasing), compared with a pass over a flat array of the same
// coordinates.
[[cpp11::register]] cpp11::writable::doubles perf_visit_(int devnum)
{
  Page& page = last_page(devnum);
  NoopVisitor v;
  auto t0 = clk::now();
  for_each_draw_call(page.dcs, [&](const DrawCall& dc) { dc.visit(&v); });
  auto t1 = clk::now();
  std::vector<float> xy;
  xy.reserve(page.dcs.size() * 2);
  for_each_draw_call(page.dcs,
                     [&](const DrawCall& dc)
                     {
                       if (const Circle* c = as_circle(&dc))
                       {
                         xy.push_back(static_cast<float>(c->pos.x));
                         xy.push_back(static_cast<float>(c->pos.y));
                       }
                     });
  auto t2 = clk::now();
  double acc = 0;
  for (float f : xy) acc += f;
  auto t3 = clk::now();

  using namespace cpp11::literals;
  return cpp11::writable::doubles(
      {"visit_pass"_nm = secs(t0, t1), "to_soa"_nm = secs(t1, t2),
       "soa_pass"_nm = secs(t2, t3), "n"_nm = static_cast<double>(page.dcs.size()),
       "checksum"_nm = v.acc + acc});
}

// Synthetic: build and destroy n circles with the current representation
// (draw stream buffer, then moved to the page as in dev_mode) versus a
// structure-of-arrays batch (float x/y, one shared style).
[[cpp11::register]] cpp11::writable::doubles perf_alloc_(int n)
{
  std::mt19937 rng(1);
  std::uniform_real_distribution<double> ux(0, 720), uy(0, 576);
  std::vector<double> x(n), y(n);
  for (int i = 0; i < n; ++i)
  {
    x[i] = ux(rng);
    y[i] = uy(rng);
  }
  LineInfo li{color::rgba(0, 0, 0, 255), 1, 0, LineInfo::GC_ROUND_CAP,
              LineInfo::GC_ROUND_JOIN, 10};

  auto t0 = clk::now();
  {
    DrawStream buf;
    for (int i = 0; i < n; ++i)
    {
      buf.circle(li, 0, {x[i], y[i]}, 2.7);
    }
    Page page(0, {720, 576});
    page.put(std::move(buf));
    auto t1 = clk::now();
    page.dcs.clear();
    auto t2 = clk::now();

    struct Batch
    {
      std::vector<float> x, y;
      float r;
      LineInfo line;
      color_t fill;
    };
    auto t3 = clk::now();
    Batch b{{}, {}, 2.7f, li, 0};
    for (int i = 0; i < n; ++i)
    {
      b.x.push_back(static_cast<float>(x[i]));
      b.y.push_back(static_cast<float>(y[i]));
    }
    auto t4 = clk::now();
    const double soa_bytes = (b.x.capacity() + b.y.capacity()) * sizeof(float);
    {
      Batch gone = std::move(b);
    }
    auto t5 = clk::now();

    using namespace cpp11::literals;
    return cpp11::writable::doubles(
        {"current_build"_nm = secs(t0, t1), "current_destroy"_nm = secs(t1, t2),
         "soa_build"_nm = secs(t3, t4), "soa_destroy"_nm = secs(t4, t5),
         "soa_bytes"_nm = soa_bytes, "n"_nm = static_cast<double>(n)});
  }
}

// SVG output variants on the real last page:
//   current  RendererSVG as shipped
//   grouped  batch runs share one <g style>, circles carry geometry only
//   path     each batch run becomes a single <path> of arc pairs
[[cpp11::register]] cpp11::writable::list perf_svg_variants_(int devnum, std::string prefix)
{
  Page& page = last_page(devnum);
  using namespace cpp11::literals;
  cpp11::writable::list out;
  std::vector<std::string> names;

  auto record = [&](const char* name, double s, const fmt::memory_buffer& os,
                    double runs)
  {
    out.push_back(cpp11::writable::doubles(
        {"seconds"_nm = s, "bytes"_nm = static_cast<double>(os.size()), "runs"_nm = runs}));
    names.emplace_back(name);
    if (!prefix.empty()) write_file(prefix + "_" + name + ".svg", os);
  };

  {
    auto t0 = clk::now();
    RendererSVG r(nullptr);
    r.render(page, 1.0);
    auto t1 = clk::now();
    record("current", secs(t0, t1), r.os, NA_REAL);
  }
  double runs = 0;
  {
    fmt::memory_buffer os;
    auto t0 = clk::now();
    svg_variant(page, os,
                [&](fmt::memory_buffer& o, const std::vector<std::unique_ptr<DrawCall>>& dcs,
                    std::size_t i, std::size_t j)
                {
                  ++runs;
                  const Circle* c = as_circle(dcs[i].get());
                  fmt::format_to(std::back_inserter(o), "<g style=\"");
                  svg_style(o, c);
                  fmt::format_to(std::back_inserter(o), "\">\n");
                  for (std::size_t k = i; k < j; ++k)
                  {
                    const Circle* d = static_cast<const Circle*>(dcs[k].get());
                    fmt::format_to(std::back_inserter(o),
                                   "<circle cx=\"{:.2f}\" cy=\"{:.2f}\" r=\"{:.2f}\"/>\n",
                                   d->pos.x, d->pos.y, d->radius);
                  }
                  fmt::format_to(std::back_inserter(o), "</g>\n");
                });
    auto t1 = clk::now();
    record("grouped", secs(t0, t1), os, runs);
  }
  {
    fmt::memory_buffer os;
    double prun = 0;
    auto t0 = clk::now();
    svg_variant(page, os,
                [&](fmt::memory_buffer& o, const std::vector<std::unique_ptr<DrawCall>>& dcs,
                    std::size_t i, std::size_t j)
                {
                  ++prun;
                  const Circle* c = as_circle(dcs[i].get());
                  const double r = c->radius;
                  fmt::format_to(std::back_inserter(o), "<path style=\"");
                  svg_style(o, c);
                  fmt::format_to(std::back_inserter(o), "\" d=\"");
                  for (std::size_t k = i; k < j; ++k)
                  {
                    const Circle* d = static_cast<const Circle*>(dcs[k].get());
                    fmt::format_to(std::back_inserter(o),
                                   "M{:.2f} {:.2f}a{:.2f} {:.2f} 0 1 0 {:.2f} 0a{:.2f} "
                                   "{:.2f} 0 1 0 {:.2f} 0",
                                   d->pos.x - r, d->pos.y, r, r, 2 * r, r, r, -2 * r);
                  }
                  fmt::format_to(std::back_inserter(o), "\"/>\n");
                });
    auto t1 = clk::now();
    record("path", secs(t0, t1), os, prun);
  }
  out.names() = names;
  return out;
}

// Raster variants on the real last page, at the page's own size:
//   current       RendererCairo::render_page as shipped (raster only)
//   current_noaa  same with antialiasing off
//   batched       one cairo path + one fill/stroke per batch run
//   stamp         per circle: cairo_set_source_surface(stamp) + cairo_paint
//   blit          per circle: plain C++ source-over copy of the stamp
// plus the PNG encode time of the result of `current`.
[[cpp11::register]] cpp11::writable::doubles perf_cairo_variants_(int devnum,
                                                                  std::string png_path)
{
  Page& page = last_page(devnum);
  const int w = static_cast<int>(page.size.x), h = static_cast<int>(page.size.y);
  CairoProbe p;
  using namespace cpp11::literals;
  double t_current, t_noaa, t_png, t_batched, t_stamp, t_blit;
  double png_bytes;

  {
    p.begin(w, h);
    auto t0 = clk::now();
    p.render_page(&page);
    cairo_surface_flush(p.surface);
    auto t1 = clk::now();
    std::vector<unsigned char> png;
    cairo_surface_write_to_png_stream(p.surface, png_sink, &png);
    auto t2 = clk::now();
    t_current = secs(t0, t1);
    t_png = secs(t1, t2);
    png_bytes = static_cast<double>(png.size());
    if (!png_path.empty()) cairo_surface_write_to_png(p.surface, (png_path + "_current.png").c_str());
    p.end();
  }
  {
    p.begin(w, h);
    cairo_set_antialias(p.cr, CAIRO_ANTIALIAS_NONE);
    auto t0 = clk::now();
    p.render_page(&page);
    cairo_surface_flush(p.surface);
    t_noaa = secs(t0, clk::now());
    p.end();
  }

  // Shared loop: circles in batch-safe runs go to `run`, the rest through the
  // normal visitor.
  auto loop = [&](auto run)
  {
    p.background(page);
    clip_id_t last = -1;
    const DcList dcs = draw_calls(page);
    std::size_t i = 0;
    while (i < dcs.size())
    {
      const DrawCall* dc = dcs[i].get();
      if (dc->clip_id != last)
      {
        p.set_clip(page, dc->clip_id);
        last = dc->clip_id;
      }
      const Circle* c = as_circle(dc);
      if (c && batch_safe(c))
      {
        std::size_t j = i + 1;
        while (j < dcs.size())
        {
          const Circle* d = as_circle(dcs[j].get());
          if (!d || !same_batch(c, d)) break;
          ++j;
        }
        run(dcs, i, j);
        i = j;
        continue;
      }
      dc->visit(&p);
      ++i;
    }
    cairo_surface_flush(p.surface);
  };

  {
    p.begin(w, h);
    auto t0 = clk::now();
    loop(
        [&](const std::vector<std::unique_ptr<DrawCall>>& dcs, std::size_t i, std::size_t j)
        {
          const Circle* c = as_circle(dcs[i].get());
          const double r = c->radius > 0.5 ? c->radius : 0.5;
          cairo_new_path(p.cr);
          for (std::size_t k = i; k < j; ++k)
          {
            const Circle* d = static_cast<const Circle*>(dcs[k].get());
            cairo_new_sub_path(p.cr);
            cairo_arc(p.cr, d->pos.x, d->pos.y, r, 0, 2 * 3.14159265358979323846);
          }
          if (!color::transparent(c->fill))
          {
            cairo_set_fill_rule(p.cr, CAIRO_FILL_RULE_WINDING);
            cairo_rgba(p.cr, c->fill);
            cairo_fill_preserve(p.cr);
          }
          if (!color::transparent(c->line.col))
          {
            cairo_line_style(p.cr, c->line);
            cairo_rgba(p.cr, c->line.col);
            cairo_stroke(p.cr);
          }
          cairo_new_path(p.cr);
        });
    t_batched = secs(t0, clk::now());
    if (!png_path.empty()) cairo_surface_write_to_png(p.surface, (png_path + "_batched.png").c_str());
    p.end();
  }
  {
    p.begin(w, h);
    auto t0 = clk::now();
    loop(
        [&](const std::vector<std::unique_ptr<DrawCall>>& dcs, std::size_t i, std::size_t j)
        {
          Stamp st = make_stamp(as_circle(dcs[i].get()));
          for (std::size_t k = i; k < j; ++k)
          {
            const Circle* d = static_cast<const Circle*>(dcs[k].get());
            cairo_set_source_surface(p.cr, st.s, std::round(d->pos.x - st.off),
                                     std::round(d->pos.y - st.off));
            cairo_paint(p.cr);
          }
          cairo_surface_destroy(st.s);
        });
    t_stamp = secs(t0, clk::now());
    p.end();
  }
  {
    p.begin(w, h);
    auto t0 = clk::now();
    loop(
        [&](const std::vector<std::unique_ptr<DrawCall>>& dcs, std::size_t i, std::size_t j)
        {
          Stamp st = make_stamp(as_circle(dcs[i].get()));
          const Clip& cp = *std::find_if(page.cps.begin(), page.cps.end(),
                                         [&](const Clip& c)
                                         { return c.id == dcs[i]->clip_id; });
          cairo_surface_flush(p.surface);
          auto* data = reinterpret_cast<uint32_t*>(cairo_image_surface_get_data(p.surface));
          const int stride = cairo_image_surface_get_stride(p.surface) / 4;
          const int cx0 = static_cast<int>(std::floor(cp.rect.x));
          const int cy0 = static_cast<int>(std::floor(cp.rect.y));
          const int cx1 = static_cast<int>(std::ceil(cp.rect.x + cp.rect.width));
          const int cy1 = static_cast<int>(std::ceil(cp.rect.y + cp.rect.height));
          for (std::size_t k = i; k < j; ++k)
          {
            const Circle* d = static_cast<const Circle*>(dcs[k].get());
            blit(data, stride, w, h, st, static_cast<int>(std::lround(d->pos.x - st.off)),
                 static_cast<int>(std::lround(d->pos.y - st.off)), cx0, cy0, cx1, cy1);
          }
          cairo_surface_mark_dirty(p.surface);
          cairo_surface_destroy(st.s);
        });
    t_blit = secs(t0, clk::now());
    if (!png_path.empty()) cairo_surface_write_to_png(p.surface, (png_path + "_blit.png").c_str());
    p.end();
  }

  return cpp11::writable::doubles(
      {"current"_nm = t_current, "current_noaa"_nm = t_noaa, "batched"_nm = t_batched,
       "stamp"_nm = t_stamp, "blit"_nm = t_blit, "png_encode"_nm = t_png,
       "png_bytes"_nm = png_bytes});
}

// Time the per-label font resolution + string width calls dev_text makes.
[[cpp11::register]] cpp11::writable::doubles perf_strwidth_(int devnum,
                                                            cpp11::strings labels,
                                                            double cex)
{
  auto dev = unigd_device::from_device_number(devnum);
  if (!dev) cpp11::stop("not a unigd device");
  R_GE_gcontext gc;
  std::memset(&gc, 0, sizeof(gc));
  gc.ps = 12;
  gc.cex = cex;
  gc.fontface = 1;
  gc.col = color::rgba(0, 0, 0, 255);
  std::vector<std::string> labs(labels.begin(), labels.end());
  pDevDesc dd = GEgetDevice(devnum - 1)->dev;
  auto t0 = clk::now();
  double acc = 0;
  for (const auto& s : labs) acc += dev->resolve_font(gc.fontfamily, gc.fontface).weight;
  auto t1 = clk::now();
  for (const auto& s : labs) acc += dev->dev_strWidth(s.c_str(), &gc, dd);
  auto t2 = clk::now();
  using namespace cpp11::literals;
  return cpp11::writable::doubles({"resolve_font"_nm = secs(t0, t1),
                                   "strWidth"_nm = secs(t1, t2),
                                   "n"_nm = static_cast<double>(labs.size()),
                                   "checksum"_nm = acc});
}
