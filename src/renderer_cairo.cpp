#include "renderer_cairo.h"

#ifndef UNIGD_NO_CAIRO

#include <algorithm>
#include <cairo-pdf.h>
#include <cairo-ps.h>
#include <cmath>
#include <sstream>

#include "base_64.h"  // for RendererCairoPngBase64

#ifndef UNIGD_NO_TIFF
#include <tiffio.hxx>
#endif

// Glyph runs are drawn from their font files with FreeType where Cairo has it
// (as R's Cairo device), else from the outlines recorded with them.
#if !defined(UNIGD_NO_FREETYPE) && CAIRO_HAS_FT_FONT
#define UNIGD_CAIRO_FT
#include <cairo-ft.h>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <tuple>
#include <utility>
#endif

// Implementation based on grDevices::cairo
// https://github.com/wch/r-source/blob/trunk/src/library/grDevices/src/cairo/cairoFns.c

namespace unigd
{
namespace renderers
{
constexpr double MATH_PI{3.14159265358979323846};

// Cairo image surfaces are limited to 32767 px per side.
constexpr int max_image_side = 32767;
// Pixels of a mask drawn in pixels on vector output.
constexpr double max_mask_pixels = 4096.0 * 4096.0;

inline void set_color(cairo_t* cr, color_t col)
{
  color_t alpha = color::alpha(col);
  double red = color::red_frac(col);
  double green = color::green_frac(col);
  double blue = color::blue_frac(col);

  /* This optimization should not be necessary, but alpha = 1 seems
 to cause image fallback in some backends */
  if (alpha == color::byte_mask)
  {
    cairo_set_source_rgb(cr, red, green, blue);
  }
  else
  {
    cairo_set_source_rgba(cr, red, green, blue, color::byte_frac(alpha));
  }
}

void set_linetype(cairo_t* cr, const LineInfo& line)
{
  cairo_line_cap_t lcap = CAIRO_LINE_CAP_SQUARE;
  cairo_line_join_t ljoin = CAIRO_LINE_JOIN_ROUND;
  switch (line.lend)
  {
    case LineInfo::GC_ROUND_CAP:
      lcap = CAIRO_LINE_CAP_ROUND;
      break;
    case LineInfo::GC_BUTT_CAP:
      lcap = CAIRO_LINE_CAP_BUTT;
      break;
    case LineInfo::GC_SQUARE_CAP:
      lcap = CAIRO_LINE_CAP_SQUARE;
      break;
  }
  switch (line.ljoin)
  {
    case LineInfo::GC_ROUND_JOIN:
      ljoin = CAIRO_LINE_JOIN_ROUND;
      break;
    case LineInfo::GC_MITRE_JOIN:
      ljoin = CAIRO_LINE_JOIN_MITER;
      break;
    case LineInfo::GC_BEVEL_JOIN:
      ljoin = CAIRO_LINE_JOIN_BEVEL;
      break;
  }
  cairo_set_line_width(cr, (line.lwd > 0.01 ? line.lwd : 0.01) / 96.0 * 72);
  cairo_set_line_cap(cr, lcap);
  cairo_set_line_join(cr, ljoin);
  cairo_set_miter_limit(cr, line.lmitre);

  if (line.lty == LineInfo::TY_BLANK || line.lty == renderers::LineInfo::TY_SOLID)
  {
    cairo_set_dash(cr, nullptr, 0, 0);
  }
  else
  {
    double ls[16], lwd = (line.lwd > 1) ? line.lwd : 1;
    int l;
    /* Use unsigned int otherwise right shift of 'dt'
   may not terminate for loop */
    unsigned int dt = line.lty;
    for (l = 0; dt != 0; dt >>= 4, l++)
    {
      ls[l] = (dt & 0xF) * lwd / 96.0 * 72;
    }
    cairo_set_dash(cr, ls, l, 0);
  }
}

// Cairo 1.14 (webR's) splits curves of dashed strokes through a cast function
// pointer of another signature, which traps in WebAssembly (R's own Cairo
// devices crash on dashed circles there too). Replaces the curves of the
// current path with line segments within Cairo's tolerance.
static void flatten_dashed_curves(cairo_t* cr)
{
#ifdef __EMSCRIPTEN__
  if (cairo_get_dash_count(cr) == 0)
  {
    return;
  }
  cairo_path_t* path = cairo_copy_path(cr);
  bool curved = false;
  for (int i = 0; path->status == CAIRO_STATUS_SUCCESS && i < path->num_data;
       i += path->data[i].header.length)
  {
    curved = curved || path->data[i].header.type == CAIRO_PATH_CURVE_TO;
  }
  if (!curved)
  {
    cairo_path_destroy(path);
    return;
  }
  const double tolerance = cairo_get_tolerance(cr);
  cairo_new_path(cr);
  double cx = 0, cy = 0;
  for (int i = 0; i < path->num_data; i += path->data[i].header.length)
  {
    const cairo_path_data_t* d = &path->data[i];
    switch (d->header.type)
    {
      case CAIRO_PATH_MOVE_TO:
        cx = d[1].point.x;
        cy = d[1].point.y;
        cairo_move_to(cr, cx, cy);
        break;
      case CAIRO_PATH_LINE_TO:
        cx = d[1].point.x;
        cy = d[1].point.y;
        cairo_line_to(cr, cx, cy);
        break;
      case CAIRO_PATH_CURVE_TO:
      {
        const double x1 = d[1].point.x, y1 = d[1].point.y;
        const double x2 = d[2].point.x, y2 = d[2].point.y;
        const double x3 = d[3].point.x, y3 = d[3].point.y;
        // Uniform steps keep within (3/4) max |second difference| / n^2.
        double ax = cx - 2 * x1 + x2, ay = cy - 2 * y1 + y2;
        double bx = x1 - 2 * x2 + x3, by = y1 - 2 * y2 + y3;
        cairo_user_to_device_distance(cr, &ax, &ay);
        cairo_user_to_device_distance(cr, &bx, &by);
        const double m = std::max(std::hypot(ax, ay), std::hypot(bx, by));
        const int n = std::min(
            1024,
            std::max(1, static_cast<int>(std::ceil(std::sqrt(0.75 * m / tolerance)))));
        for (int k = 1; k <= n; ++k)
        {
          const double t = static_cast<double>(k) / n, u = 1 - t;
          const double a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, e = t * t * t;
          cairo_line_to(cr, a * cx + b * x1 + c * x2 + e * x3,
                        a * cy + b * y1 + c * y2 + e * y3);
        }
        cx = x3;
        cy = y3;
        break;
      }
      case CAIRO_PATH_CLOSE_PATH:
        cairo_close_path(cr);
        break;
    }
  }
  cairo_path_destroy(path);
#endif
}

void stroke_path(cairo_t* cr)
{
  flatten_dashed_curves(cr);
  cairo_stroke(cr);
}

static cairo_extend_t cairo_extend(Pattern::Extend t_extend)
{
  switch (t_extend)
  {
    case Pattern::REPEAT:
      return CAIRO_EXTEND_REPEAT;
    case Pattern::REFLECT:
      return CAIRO_EXTEND_REFLECT;
    case Pattern::NONE:
      return CAIRO_EXTEND_NONE;
    default:
      return CAIRO_EXTEND_PAD;
  }
}

// As R's Cairo device (cairoFns.c).
cairo_pattern_t* RendererCairo::create_pattern(const Pattern& t_pattern)
{
  cairo_pattern_t* pattern = nullptr;
  switch (t_pattern.type)
  {
    case Pattern::LINEAR_GRADIENT:
      pattern = cairo_pattern_create_linear(t_pattern.p1.x, t_pattern.p1.y,
                                            t_pattern.p2.x, t_pattern.p2.y);
      break;
    case Pattern::RADIAL_GRADIENT:
      pattern = cairo_pattern_create_radial(t_pattern.p1.x, t_pattern.p1.y, t_pattern.r1,
                                            t_pattern.p2.x, t_pattern.p2.y, t_pattern.r2);
      break;
    case Pattern::TILING:
    {
      const auto& tile = t_pattern.tile;
      if (!t_pattern.content || !(tile.width > 0) || !(tile.height > 0) ||
          !std::isfinite(tile.x) || !std::isfinite(tile.y) ||
          !std::isfinite(tile.width) || !std::isfinite(tile.height))
      {
        return nullptr;
      }
      // The tile is drawn on a surface of its own at the output's resolution,
      // scaled to fill it exactly (as R's Cairo device fills a group the size
      // of the window), and the pattern maps the surface back to the tile.
      const auto side = [&](double t_len)
      {
        return static_cast<int>(
            std::min(std::max(std::ceil(t_len * m_scale), 1.0), double{max_image_side}));
      };
      const int w = side(tile.width);
      const int h = side(tile.height);
      cairo_matrix_t tm;
      cairo_matrix_init_scale(&tm, w / tile.width, h / tile.height);
      cairo_matrix_translate(&tm, -tile.x, -tile.y);
      cairo_surface_t* target = cairo_surface_create_similar(
          cairo_get_target(cr), CAIRO_CONTENT_COLOR_ALPHA, w, h);
      cairo_t* outer = cr;
      cr = cairo_create(target);
      cairo_set_matrix(cr, &tm);
      render_page(t_pattern.content.get());
      cairo_destroy(cr);
      cr = outer;
      pattern = cairo_pattern_create_for_surface(target);
      cairo_surface_destroy(target);
      cairo_pattern_set_matrix(pattern, &tm);
      break;
    }
  }
  if (pattern == nullptr)
  {
    return nullptr;
  }
  for (const auto& stop : t_pattern.stops)
  {
    if (color::opaque(stop.col))
    {
      cairo_pattern_add_color_stop_rgb(pattern, stop.offset, color::red_frac(stop.col),
                                       color::green_frac(stop.col),
                                       color::blue_frac(stop.col));
    }
    else
    {
      cairo_pattern_add_color_stop_rgba(
          pattern, stop.offset, color::red_frac(stop.col), color::green_frac(stop.col),
          color::blue_frac(stop.col), color::alpha_frac(stop.col));
    }
  }
  cairo_pattern_set_extend(pattern, cairo_extend(t_pattern.extend));
  if (cairo_pattern_status(pattern) != CAIRO_STATUS_SUCCESS)
  {
    cairo_pattern_destroy(pattern);
    return nullptr;
  }
  return pattern;
}

void RendererCairo::create_patterns(const DrawStream& t_dcs)
{
  for (const auto& pattern : t_dcs.patterns())
  {
    if (m_patterns.count(pattern.get()) == 0)
    {
      m_patterns[pattern.get()] = create_pattern(*pattern);
    }
  }
}

// Alpha of a luminance mask: the luminance of its premultiplied colour (as in
// SVG, with the coefficients of feColorMatrix luminanceToAlpha).
static cairo_surface_t* luminance_to_alpha(cairo_surface_t* t_argb)
{
  cairo_surface_flush(t_argb);
  const int w = cairo_image_surface_get_width(t_argb);
  const int h = cairo_image_surface_get_height(t_argb);
  cairo_surface_t* a8 = cairo_image_surface_create(CAIRO_FORMAT_A8, w, h);
  if (cairo_surface_status(a8) != CAIRO_STATUS_SUCCESS)
  {
    return a8;
  }
  cairo_surface_flush(a8);
  const unsigned char* src = cairo_image_surface_get_data(t_argb);
  unsigned char* dst = cairo_image_surface_get_data(a8);
  const int src_stride = cairo_image_surface_get_stride(t_argb);
  const int dst_stride = cairo_image_surface_get_stride(a8);
  for (int y = 0; y < h; ++y)
  {
    const auto* row =
        reinterpret_cast<const uint32_t*>(src + std::ptrdiff_t{src_stride} * y);
    unsigned char* out = dst + std::ptrdiff_t{dst_stride} * y;
    for (int x = 0; x < w; ++x)
    {
      const uint32_t px = row[x];
      const double l = 0.2125 * ((px >> 16) & 0xFF) + 0.7154 * ((px >> 8) & 0xFF) +
                       0.0721 * (px & 0xFF);
      out[x] = static_cast<unsigned char>(std::min(std::lround(l), 255L));
    }
  }
  cairo_surface_mark_dirty(a8);
  return a8;
}

// A box (x0, y0, x1, y1) that holds what the glyphs of t_run draw, each
// within a circle about its origin: twice the size if its outline is unknown
// or empty (FreeType can still draw it, e.g. COLRv1), and with room for
// Cairo's own scaling of bitmap glyphs.
void glyph_run_box(const GlyphRun& t_run, double* t_box)
{
  double b[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};
  for (const auto& g : t_run.glyphs)
  {
    double r = 2 * t_run.size;
    if (g.outline != nullptr && (!g.outline->ops.empty() || !g.outline->raster.empty()))
    {
      const auto& box = g.outline->box;
      r = g.outline->raster.empty()
              ? g.outline->radius * t_run.size
              : std::max(std::hypot(box.x, box.y),
                         std::hypot(box.x + box.width, box.y + box.height)) +
                    std::max(box.width, box.height);
    }
    b[0] = std::min(b[0], g.pos.x - r);
    b[1] = std::min(b[1], g.pos.y - r);
    b[2] = std::max(b[2], g.pos.x + r);
    b[3] = std::max(b[3], g.pos.y + r);
  }
  std::copy(b, b + 4, t_box);
}

// A box (page coordinates) that holds what the draw calls of a page draw,
// within their clip rectangles: their geometry, widened by strokes (mitres
// and square caps included) and text by its width and size in any direction.
class content_box : public draw_call_visitor
{
 public:
  explicit content_box(const Page& t_page) : m_page(t_page)
  {
    for_each_draw_call(t_page.dcs, [&](const DrawCall& t_dc) { t_dc.visit(this); });
  }

  // x0, y0, x1, y1; x1 < x0 if nothing is drawn.
  double box[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};

  void visit(const Rect* t_dc) override
  {
    const auto& r = t_dc->rect;
    add(t_dc, r.x, r.y, r.x + r.width, r.y + r.height, pad(t_dc->line));
  }

  void visit(const Circle* t_dc) override
  {
    const double r = std::max(t_dc->radius, 0.5);
    add(t_dc, t_dc->pos.x - r, t_dc->pos.y - r, t_dc->pos.x + r, t_dc->pos.y + r,
        pad(t_dc->line));
  }

  void visit(const Line* t_dc) override
  {
    add(t_dc, std::min(t_dc->orig.x, t_dc->dest.x), std::min(t_dc->orig.y, t_dc->dest.y),
        std::max(t_dc->orig.x, t_dc->dest.x), std::max(t_dc->orig.y, t_dc->dest.y),
        pad(t_dc->line));
  }

  void visit(const Polyline* t_dc) override { points(t_dc, t_dc->points, t_dc->line); }

  void visit(const Polygon* t_dc) override { points(t_dc, t_dc->points, t_dc->line); }

  void visit(const Path* t_dc) override { points(t_dc, t_dc->points, t_dc->line); }

  void visit(const Text* t_dc) override
  {
    const double r = std::fabs(t_dc->text.txtwidth_px) + t_dc->text.fontsize;
    add(t_dc, t_dc->pos.x - r, t_dc->pos.y - r, t_dc->pos.x + r, t_dc->pos.y + r, 1);
  }

  void visit(const Raster* t_dc) override
  {
    // Rotated about its bottom left corner.
    const auto& r = t_dc->rect;
    const double a = -t_dc->rot * MATH_PI / 180;
    const double c = std::cos(a);
    const double s = std::sin(a);
    double b[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};
    for (const double u : {0.0, r.width})
    {
      for (const double v : {0.0, -r.height})
      {
        const double x = r.x + u * c - v * s;
        const double y = r.y + r.height + u * s + v * c;
        b[0] = std::min(b[0], x);
        b[1] = std::min(b[1], y);
        b[2] = std::max(b[2], x);
        b[3] = std::max(b[3], y);
      }
    }
    add(t_dc, b[0], b[1], b[2], b[3], 1);
  }

  void visit(const StrokeFill* t_dc) override
  {
    double b[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};
    const auto point = [&](double t_x, double t_y, double t_r)
    {
      b[0] = std::min(b[0], t_x - t_r);
      b[1] = std::min(b[1], t_y - t_r);
      b[2] = std::max(b[2], t_x + t_r);
      b[3] = std::max(b[3], t_y + t_r);
    };
    for_each_outline(
        *t_dc->path,
        [&](gvertex<double> t_c, double t_r) { point(t_c.x, t_c.y, std::max(t_r, 0.5)); },
        [&](span<gvertex<double>> t_points, bool)
        {
          for (const auto& p : t_points)
          {
            point(p.x, p.y, 0);
          }
        });
    add(t_dc, b[0], b[1], b[2], b[3], pad(t_dc->line));
  }

  void visit(const Glyphs* t_dc) override
  {
    double b[4];
    glyph_run_box(*t_dc->run, b);
    add(t_dc, b[0], b[1], b[2], b[3], 1);
  }

  void visit(const GroupUse* t_dc) override
  {
    double g[4];
    group_box(*t_dc->group, g);
    if (!(g[2] > g[0]) || !(g[3] > g[1]))
    {
      return;
    }
    const auto& t = t_dc->transform;
    double b[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};
    for (const double x : {g[0], g[2]})
    {
      for (const double y : {g[1], g[3]})
      {
        const double u = t.xx * x + t.xy * y + t.x0;
        const double v = t.yx * x + t.yy * y + t.y0;
        b[0] = std::min(b[0], u);
        b[1] = std::min(b[1], v);
        b[2] = std::max(b[2], u);
        b[3] = std::max(b[3], v);
      }
    }
    add(t_dc, b[0], b[1], b[2], b[3], 1);
  }

  // The box a group's destination and source cover, within its page.
  static void group_box(const Group& t_group, double* t_box)
  {
    double b[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};
    gvertex<double> size{0, 0};
    for (const Page* p : {t_group.destination.get(), t_group.source.get()})
    {
      if (p == nullptr)
      {
        continue;
      }
      const content_box c(*p);
      size = p->size;
      b[0] = std::min(b[0], c.box[0]);
      b[1] = std::min(b[1], c.box[1]);
      b[2] = std::max(b[2], c.box[2]);
      b[3] = std::max(b[3], c.box[3]);
    }
    t_box[0] = std::max(b[0], 0.0);
    t_box[1] = std::max(b[1], 0.0);
    t_box[2] = std::min(b[2], size.x);
    t_box[3] = std::min(b[3], size.y);
  }

 private:
  const Page& m_page;

  static double pad(const LineInfo& t_line)
  {
    const double lwd = std::max(t_line.lwd, 0.01) / 96.0 * 72;
    return lwd / 2 * std::max(t_line.lmitre, 1.5) + 1;
  }

  void points(const DrawCall* t_dc, span<gvertex<double>> t_points,
              const LineInfo& t_line)
  {
    double b[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};
    for (const auto& p : t_points)
    {
      b[0] = std::min(b[0], p.x);
      b[1] = std::min(b[1], p.y);
      b[2] = std::max(b[2], p.x);
      b[3] = std::max(b[3], p.y);
    }
    add(t_dc, b[0], b[1], b[2], b[3], pad(t_line));
  }

  void add(const DrawCall* t_dc, double t_x0, double t_y0, double t_x1, double t_y1,
           double t_pad)
  {
    double x0 = t_x0 - t_pad;
    double y0 = t_y0 - t_pad;
    double x1 = t_x1 + t_pad;
    double y1 = t_y1 + t_pad;
    for (const auto& cp : m_page.cps)
    {
      if (cp.id == t_dc->clip_id)
      {
        x0 = std::max(x0, cp.rect.x);
        y0 = std::max(y0, cp.rect.y);
        x1 = std::min(x1, cp.rect.x + cp.rect.width);
        y1 = std::min(y1, cp.rect.y + cp.rect.height);
        break;
      }
    }
    if (!(x1 > x0) || !(y1 > y0))
    {
      return;
    }
    box[0] = std::min(box[0], x0);
    box[1] = std::min(box[1], y0);
    box[2] = std::max(box[2], x1);
    box[3] = std::max(box[3], y1);
  }
};

// What a mask draws, as a pattern in page coordinates. Alpha masks stay
// vector drawing on vector output. On image output, and for luminance masks
// (which Cairo has no operator for), the content is drawn in pixels, at the
// output's resolution (Cairo's fallback resolution on vector output), on a
// surface the size of the box it covers.
RendererCairo::MaskPattern RendererCairo::create_mask(const Mask& t_mask)
{
  MaskPattern r{nullptr, 0, 0, 0, 0};
  if (!t_mask.content)
  {
    return r;
  }
  const Page& content = *t_mask.content;
  const content_box cover(content);
  r.x0 = std::max(cover.box[0], 0.0);
  r.y0 = std::max(cover.box[1], 0.0);
  r.x1 = std::min(cover.box[2], content.size.x);
  r.y1 = std::min(cover.box[3], content.size.y);
  if (!(r.x1 > r.x0) || !(r.y1 > r.y0))
  {
    // Masks everything out: an empty box, nothing is drawn through it.
    r.x0 = r.y0 = r.x1 = r.y1 = 0;
    r.pattern = cairo_pattern_create_rgba(0, 0, 0, 0);
    return r;
  }
  cairo_surface_t* target = cairo_get_target(cr);
  const bool image = cairo_surface_get_type(target) == CAIRO_SURFACE_TYPE_IMAGE;
  cairo_t* outer = cr;
  cairo_matrix_t m;
  if (!image && !t_mask.luminance)
  {
    const cairo_rectangle_t ext{0, 0, content.size.x * m_scale, content.size.y * m_scale};
    cairo_surface_t* rec =
        cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, &ext);
    cr = cairo_create(rec);
    cairo_scale(cr, m_scale, m_scale);
    render_page(&content);
    cairo_destroy(cr);
    cr = outer;
    r.pattern = cairo_pattern_create_for_surface(rec);
    cairo_surface_destroy(rec);
    cairo_matrix_init_scale(&m, m_scale, m_scale);
    cairo_pattern_set_matrix(r.pattern, &m);
    if (cairo_pattern_status(r.pattern) != CAIRO_STATUS_SUCCESS)
    {
      cairo_pattern_destroy(r.pattern);
      r.pattern = nullptr;
    }
    return r;
  }
  // Pixels per page unit. On vector output at most max_mask_pixels, so large
  // pages do not take gigabytes.
  double ppu = m_scale;
  if (!image)
  {
    double xppi = 0, yppi = 0;
    cairo_surface_get_fallback_resolution(target, &xppi, &yppi);
    ppu = std::min(ppu * xppi / 72,
                   std::sqrt(max_mask_pixels / ((r.x1 - r.x0) * (r.y1 - r.y0))));
  }
  ppu = std::min(ppu, (max_image_side - 2) / std::max(r.x1 - r.x0, r.y1 - r.y0));
  const double x0 = std::floor(r.x0 * ppu);
  const double y0 = std::floor(r.y0 * ppu);
  cairo_surface_t* img =
      cairo_image_surface_create(t_mask.luminance ? CAIRO_FORMAT_ARGB32 : CAIRO_FORMAT_A8,
                                 static_cast<int>(std::ceil(r.x1 * ppu) - x0),
                                 static_cast<int>(std::ceil(r.y1 * ppu) - y0));
  cr = cairo_create(img);
  cairo_translate(cr, -x0, -y0);
  cairo_scale(cr, ppu, ppu);
  {
    // Patterns and masks drawn for pixels are not reused for vector drawing.
    const pixel_cache cache(this, !image);
    render_page(&content);
  }
  cairo_destroy(cr);
  cr = outer;
  if (t_mask.luminance)
  {
    cairo_surface_t* a8 = luminance_to_alpha(img);
    cairo_surface_destroy(img);
    img = a8;
  }
  r.pattern = cairo_pattern_create_for_surface(img);
  cairo_surface_destroy(img);
  cairo_matrix_init(&m, ppu, 0, 0, ppu, -x0, -y0);
  cairo_pattern_set_matrix(r.pattern, &m);
  if (cairo_pattern_status(r.pattern) != CAIRO_STATUS_SUCCESS)
  {
    cairo_pattern_destroy(r.pattern);
    r.pattern = nullptr;
  }
  return r;
}

void RendererCairo::create_masks(const DrawStream& t_dcs)
{
  for (const auto& mask : t_dcs.masks())
  {
    if (m_masks.count(mask.get()) == 0)
    {
      m_masks[mask.get()] = create_mask(*mask);
    }
  }
}

// The device box of the user box t_x0, t_y0, t_x1, t_y1 under t_m.
static void device_box(const cairo_matrix_t& t_m, double t_x0, double t_y0, double t_x1,
                       double t_y1, double* t_box)
{
  const double xs[4] = {t_x0, t_x1, t_x1, t_x0};
  const double ys[4] = {t_y0, t_y0, t_y1, t_y1};
  for (int i = 0; i < 4; ++i)
  {
    double x = xs[i];
    double y = ys[i];
    cairo_matrix_transform_point(&t_m, &x, &y);
    t_box[0] = i == 0 ? x : std::min(t_box[0], x);
    t_box[1] = i == 0 ? y : std::min(t_box[1], y);
    t_box[2] = i == 0 ? x : std::max(t_box[2], x);
    t_box[3] = i == 0 ? y : std::max(t_box[3], y);
  }
}

bool RendererCairo::begin_mask(double t_x0, double t_y0, double t_x1, double t_y1)
{
  if (!(m_mask->x1 > m_mask->x0) || !(m_mask->y1 > m_mask->y0))
  {
    return false;
  }
  cairo_matrix_t ctm;
  cairo_get_matrix(cr, &ctm);
  double a[4];
  double b[4];
  device_box(ctm, t_x0, t_y0, t_x1, t_y1, a);
  device_box(m_page_matrix, m_mask->x0, m_mask->y0, m_mask->x1, m_mask->y1, b);
  // Unbounded operators change what lies outside the shape too.
  const cairo_operator_t op = cairo_get_operator(cr);
  if (op == CAIRO_OPERATOR_CLEAR || op == CAIRO_OPERATOR_SOURCE ||
      op == CAIRO_OPERATOR_IN || op == CAIRO_OPERATOR_OUT ||
      op == CAIRO_OPERATOR_DEST_IN || op == CAIRO_OPERATOR_DEST_ATOP)
  {
    std::copy(b, b + 4, a);
  }
  // In whole device units, with a margin for antialiasing, so the clip does
  // not cut into what is drawn.
  const double x0 = std::floor(std::max(a[0], b[0])) - 1;
  const double y0 = std::floor(std::max(a[1], b[1])) - 1;
  const double x1 = std::ceil(std::min(a[2], b[2])) + 1;
  const double y1 = std::ceil(std::min(a[3], b[3])) + 1;
  if (!(x1 - x0 > 2) || !(y1 - y0 > 2))
  {
    return false;
  }
  cairo_save(cr);
  cairo_identity_matrix(cr);
  cairo_new_path(cr);
  cairo_rectangle(cr, x0, y0, x1 - x0, y1 - y0);
  cairo_clip(cr);
  cairo_set_matrix(cr, &ctm);
  cairo_push_group(cr);
  return true;
}

void RendererCairo::end_mask()
{
  cairo_pop_group_to_source(cr);
  cairo_set_matrix(cr, &m_page_matrix);
  cairo_mask(cr, m_mask->pattern);
  cairo_restore(cr);
}

// As R's Cairo device, each fill and each stroke of a masked shape is drawn
// in a group that is painted through the mask.
// R's Cairo device draws each shape of a group's source with operator clear
// or source in a group of its own that it paints with the operator, which
// replaces all within the clip: clear leaves nothing, source the shape. That
// is clearing the clip region, and for source drawing the shape over it.
// Masked shapes are drawn in a group anyway, painted through the mask with
// the operator.
bool RendererCairo::begin_op()
{
  const cairo_operator_t op = cairo_get_operator(cr);
  if (m_mask != nullptr || (op != CAIRO_OPERATOR_CLEAR && op != CAIRO_OPERATOR_SOURCE))
  {
    return true;
  }
  cairo_save(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
  cairo_paint(cr);
  cairo_restore(cr);
  if (op == CAIRO_OPERATOR_CLEAR)
  {
    return false;
  }
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
  m_source_over = true;
  return true;
}

void RendererCairo::end_op()
{
  if (m_source_over)
  {
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    m_source_over = false;
  }
}

void RendererCairo::fill()
{
  if (!begin_op())
  {
    return;
  }
  if (m_mask == nullptr)
  {
    cairo_fill_preserve(cr);
    end_op();
    return;
  }
  double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  cairo_fill_extents(cr, &x0, &y0, &x1, &y1);
  cairo_path_t* path = cairo_copy_path(cr);
  if (begin_mask(x0, y0, x1, y1))
  {
    cairo_append_path(cr, path);
    cairo_fill(cr);
    end_mask();
  }
  cairo_new_path(cr);
  cairo_append_path(cr, path);
  cairo_path_destroy(path);
}

void RendererCairo::stroke()
{
  if (!begin_op())
  {
    cairo_new_path(cr);
    return;
  }
  flatten_dashed_curves(cr);
  if (m_mask == nullptr)
  {
    cairo_stroke(cr);
    end_op();
    return;
  }
  double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  cairo_stroke_extents(cr, &x0, &y0, &x1, &y1);
  cairo_path_t* path = cairo_copy_path(cr);
  if (begin_mask(x0, y0, x1, y1))
  {
    cairo_append_path(cr, path);
    cairo_stroke(cr);
    end_mask();
  }
  cairo_new_path(cr);
  cairo_path_destroy(path);
}

bool RendererCairo::set_fill(color_t t_fill, const Pattern* t_pattern)
{
  if (t_pattern != nullptr)
  {
    const auto it = m_patterns.find(t_pattern);
    if (it == m_patterns.end() || it->second == nullptr)
    {
      return false;
    }
    cairo_set_source(cr, it->second);
    return true;
  }
  if (color::transparent(t_fill))
  {
    return false;
  }
  set_color(cr, t_fill);
  return true;
}

void RendererCairo::render_page(const Page* t_page)
{
  create_patterns(t_page->dcs);
  create_masks(t_page->dcs);
  cairo_get_matrix(cr, &m_page_matrix);
  // Groups are drawn at their first use and freed after their last one on
  // the page, so a page does not hold all of its groups at once.
  std::unordered_map<const Group*, std::size_t> uses;
  if (!t_page->dcs.groups().empty())
  {
    for_each_draw_call(t_page->dcs,
                       [&](const DrawCall& dc)
                       {
                         if (const auto* u = dynamic_cast<const GroupUse*>(&dc))
                         {
                           ++uses[u->group];
                         }
                       });
  }
  auto* const outer_uses = m_group_uses;
  m_group_uses = &uses;

  if (!color::transparent(t_page->fill))
  {
    cairo_new_path(cr);
    cairo_rectangle(cr, 0, 0, t_page->size.x, t_page->size.y);
    set_color(cr, t_page->fill);
    cairo_fill(cr);
  }

  const auto& first_clip = t_page->cps.front();
  clip(first_clip);
  auto last_clip_id = first_clip.id;
  const Clip* current_clip = &first_clip;
  for_each_draw_call(
      t_page->dcs,
      [&](const DrawCall& dc)
      {
        if (dc.clip_id != last_clip_id)
        {
          const auto& next_clip =
              *std::find_if(t_page->cps.begin(), t_page->cps.end(),
                            [&](const Clip& clip) { return clip.id == dc.clip_id; });

          cairo_reset_clip(
              cr);  // todo: cairo docs discourages this (but R grDevices does it)
          clip(next_clip);

          last_clip_id = next_clip.id;
          current_clip = &next_clip;
        }
        // A mask that can not be drawn is left out.
        m_mask = nullptr;
        if (dc.mask != nullptr)
        {
          const auto it = m_masks.find(dc.mask);
          if (it != m_masks.end() && it->second.pattern != nullptr)
          {
            m_mask = &it->second;
          }
        }
        m_clip = current_clip;
        dc.visit(this);
      });
  m_mask = nullptr;
  m_group_uses = outer_uses;
}

// As R's Cairo device: a clipping path is the outlines of its shapes as one
// path, filled with its rule.
void RendererCairo::clip(const Clip& t_clip)
{
  cairo_new_path(cr);
  if (!t_clip.path)
  {
    cairo_rectangle(cr, t_clip.rect.x, t_clip.rect.y, t_clip.rect.width,
                    t_clip.rect.height);
    cairo_clip(cr);
    return;
  }
  outline_path(*t_clip.path);
  cairo_set_fill_rule(
      cr, t_clip.path->winding ? CAIRO_FILL_RULE_WINDING : CAIRO_FILL_RULE_EVEN_ODD);
  cairo_clip(cr);
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
}

void RendererCairo::outline_path(const ClipPath& t_path)
{
  for_each_outline(
      t_path,
      [&](gvertex<double> t_c, double t_r)
      {
        cairo_new_sub_path(cr);
        cairo_arc(cr, t_c.x, t_c.y, t_r > 0.5 ? t_r : 0.5, 0.0, 2 * MATH_PI);
      },
      [&](span<gvertex<double>> t_points, bool t_closed)
      {
        for (std::size_t i = 0; i < t_points.size(); ++i)
        {
          if (i == 0)
          {
            cairo_move_to(cr, t_points[i].x, t_points[i].y);
          }
          else
          {
            cairo_line_to(cr, t_points[i].x, t_points[i].y);
          }
        }
        if (t_closed && !t_points.empty())
        {
          cairo_close_path(cr);
        }
      });
}

// Markers are stamped only in plain state: drawn on the output surface
// itself (no group, pattern or mask being drawn), with "over", unmasked,
// filled with a colour and clipped to a rectangle.
bool RendererCairo::plain_state(const Pattern* t_pattern) const
{
  return cairo_get_target(cr) == surface &&
         cairo_get_operator(cr) == CAIRO_OPERATOR_OVER && m_mask == nullptr &&
         t_pattern == nullptr && m_clip != nullptr && !m_clip->path;
}

void RendererCairo::visit(const Rect* t_rect)
{
  if (plain_state(t_rect->pattern) &&
      m_stamp.rect(t_rect->rect, t_rect->fill, t_rect->line, m_clip->rect))
  {
    return;
  }
  cairo_new_path(cr);

  cairo_rectangle(cr, t_rect->rect.x, t_rect->rect.y, t_rect->rect.width,
                  t_rect->rect.height);

  if (set_fill(t_rect->fill, t_rect->pattern))
  {
    fill();
  }
  if (!color::transparent(t_rect->line.col) && t_rect->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_rect->line);
    set_color(cr, t_rect->line.col);
    stroke();
  }
}

void RendererCairo::visit(const Text* t_text)
{
  if (color::transparent(t_text->col))
  {
    return;
  }
  cairo_save(cr);

  // Pieces of the string with the family that draws them: the toy font API
  // has no glyph fallback of its own.
  struct Piece
  {
    std::string str;
    std::string family;
  };

  std::vector<Piece> pieces;
  const auto str = t_text->str;
  const std::string family(t_text->text.font_family);
  std::size_t pos = 0;
  for (const auto& run : t_text->text.fallback)
  {
    if (run.begin > pos)
    {
      pieces.push_back({std::string(str.substr(pos, run.begin - pos)), family});
    }
    pieces.push_back({std::string(str.substr(run.begin, run.end - run.begin)),
                      std::string(run.font_family)});
    pos = run.end;
  }
  if (pos < str.size() || pieces.empty())
  {
    pieces.push_back({std::string(str.substr(pos)), family});
  }

  const auto slant =
      t_text->text.italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL;
  const auto weight =
      (t_text->text.weight >= 700) ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL;
  const auto select = [&](const Piece& p)
  {
    cairo_select_font_face(cr, p.family.c_str(), slant, weight);
    cairo_set_font_size(cr, t_text->text.fontsize);
  };

  cairo_move_to(cr, t_text->pos.x, t_text->pos.y);
  if (t_text->rot != 0.0)
  {
    cairo_rotate(cr, -t_text->rot / 180.0 * MATH_PI);
  }
  if (t_text->hadj != 0.0)
  {
    double advance = 0;
    for (const auto& p : pieces)
    {
      select(p);
      cairo_text_extents_t te;
      cairo_text_extents(cr, p.str.c_str(), &te);
      advance += te.x_advance;
    }
    cairo_rel_move_to(cr, -advance * t_text->hadj, 0);
  }
  set_color(cr, t_text->col);
  double x = 0;
  double y = 0;
  bool masked = false;
  if (m_mask != nullptr)
  {
    // Bounded by the outlines of the glyphs.
    cairo_get_current_point(cr, &x, &y);
    cairo_new_path(cr);
    cairo_move_to(cr, x, y);
    for (const auto& p : pieces)
    {
      select(p);
      cairo_text_path(cr, p.str.c_str());
    }
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    cairo_fill_extents(cr, &x0, &y0, &x1, &y1);
    masked = begin_mask(x0, y0, x1, y1);
    if (!masked)
    {
      cairo_restore(cr);
      return;
    }
    cairo_move_to(cr, x, y);
  }
  if (!begin_op())
  {
    cairo_new_path(cr);
    cairo_restore(cr);
    return;
  }
  for (const auto& p : pieces)
  {
    select(p);
    cairo_show_text(cr, p.str.c_str());
  }
  end_op();
  if (masked)
  {
    end_mask();
  }

  cairo_restore(cr);
}

#ifdef UNIGD_CAIRO_FT
// The Cairo font face of a font file, kept with its FreeType face for the
// session: no destroy callback points into this library, which can be
// unloaded while Cairo still caches faces. The file is read into memory, so
// it is not held open, and a file that changes (time or size) is read again.
// Null if FreeType can not load it (tried again next time).
static cairo_font_face_t* ft_font_face(const GlyphFace& t_face)
{
  static std::mutex mutex;
  static FT_Library library = nullptr;
  // By file, time and size: the file's bytes, which its faces use.
  using file_key = std::tuple<std::string, long long, long long>;
  static std::map<file_key, std::unique_ptr<std::string>> files;
  static std::map<std::pair<file_key, int>, cairo_font_face_t*> faces;

  struct stat st;
  if (t_face.index < 0 || stat(t_face.file.c_str(), &st) != 0)
  {
    return nullptr;
  }
  const file_key fkey{t_face.file, static_cast<long long>(st.st_mtime),
                      static_cast<long long>(st.st_size)};
  const auto key = std::make_pair(fkey, t_face.index);
  const std::lock_guard<std::mutex> lock(mutex);
  const auto it = faces.find(key);
  if (it != faces.end())
  {
    return it->second;
  }
  if (library == nullptr && FT_Init_FreeType(&library) != 0)
  {
    library = nullptr;
    return nullptr;
  }
  auto& data = files[fkey];
  if (!data)
  {
    std::ifstream in(t_face.file, std::ios::binary);
    std::ostringstream buf;
    buf << in.rdbuf();
    if (!in || buf.str().empty())
    {
      files.erase(fkey);
      return nullptr;
    }
    data = std::make_unique<std::string>(buf.str());
  }
  FT_Face face = nullptr;
  if (FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte*>(data->data()),
                         static_cast<FT_Long>(data->size()), t_face.index, &face) != 0)
  {
    return nullptr;
  }
  cairo_font_face_t* font_face = cairo_ft_font_face_create_for_ft_face(face, 0);
  if (cairo_font_face_status(font_face) != CAIRO_STATUS_SUCCESS)
  {
    cairo_font_face_destroy(font_face);
    FT_Done_Face(face);
    return nullptr;
  }
  faces.emplace(key, font_face);
  return font_face;
}

// The scaled font of t_run's font file in cr: its size, each glyph rotated
// about its origin, with the options Cairo would use (the surface's). Null if
// it can not be made (instead of putting cr into an error state).
static cairo_scaled_font_t* ft_scaled_font(cairo_t* cr, const GlyphRun& t_run)
{
  // Variable font axes need Cairo 1.16, and pixels: PDF and PS output embed
  // one instance of a variable font for all runs (as R's cairo_pdf() with
  // Cairo 1.18). The outlines have the axes.
  if (!t_run.face->variations.empty() &&
      (CAIRO_VERSION < CAIRO_VERSION_ENCODE(1, 16, 0) ||
       cairo_surface_get_type(cairo_get_group_target(cr)) != CAIRO_SURFACE_TYPE_IMAGE))
  {
    return nullptr;
  }
  cairo_font_face_t* face = ft_font_face(*t_run.face);
  if (face == nullptr)
  {
    return nullptr;
  }
  cairo_matrix_t m;
  cairo_matrix_init_scale(&m, t_run.size, t_run.size);
  cairo_matrix_rotate(&m, -t_run.rot / 180.0 * MATH_PI);
  cairo_matrix_t ctm;
  cairo_get_matrix(cr, &ctm);
  cairo_font_options_t* options = cairo_font_options_create();
  cairo_surface_get_font_options(cairo_get_group_target(cr), options);
#if CAIRO_VERSION >= CAIRO_VERSION_ENCODE(1, 16, 0)
  if (!t_run.face->variations.empty())
  {
    // As R's Cairo device: "wght=700,wdth=80".
    std::string variations;
    for (const auto& v : t_run.face->variations)
    {
      fmt::format_to(std::back_inserter(variations), "{}{}={}",
                     variations.empty() ? "" : ",", v.axis, v.value);
    }
    cairo_font_options_set_variations(options, variations.c_str());
  }
#endif
  cairo_scaled_font_t* font = cairo_scaled_font_create(face, &m, &ctm, options);
  cairo_font_options_destroy(options);
  if (cairo_scaled_font_status(font) != CAIRO_STATUS_SUCCESS)
  {
    cairo_scaled_font_destroy(font);
    return nullptr;
  }
  return font;
}
#endif

bool cairo_ft_glyphs()
{
#ifdef UNIGD_CAIRO_FT
  return true;
#else
  return false;
#endif
}

// As R's Cairo device: the glyph IDs of the font file (cairo-ft), each at its
// position and rotated about it.
void RendererCairo::visit(const Glyphs* t_glyphs)
{
  const GlyphRun& run = *t_glyphs->run;
  if (color::transparent(t_glyphs->col) || run.glyphs.empty())
  {
    return;
  }
  cairo_save(cr);
  set_color(cr, t_glyphs->col);
#ifdef UNIGD_CAIRO_FT
  cairo_scaled_font_t* font = ft_scaled_font(cr, run);
  if (font != nullptr)
  {
    std::vector<cairo_glyph_t> glyphs;
    glyphs.reserve(run.glyphs.size());
    for (const auto& g : run.glyphs)
    {
      glyphs.push_back({g.id, g.pos.x, g.pos.y});
    }
    const int n = static_cast<int>(glyphs.size());
    cairo_set_scaled_font(cr, font);
    cairo_scaled_font_destroy(font);
    bool masked = false;
    if (m_mask != nullptr)
    {
      // Cairo has no extents for colour bitmap glyphs.
      double b[4];
      glyph_run_box(run, b);
      masked = begin_mask(b[0] - 1, b[1] - 1, b[2] + 1, b[3] + 1);
      if (!masked)
      {
        cairo_restore(cr);
        return;
      }
    }
    if (begin_op())
    {
      cairo_show_glyphs(cr, glyphs.data(), n);
      end_op();
    }
    if (masked)
    {
      end_mask();
    }
    cairo_restore(cr);
    return;
  }
#endif
  // The recorded outlines, and the images of bitmap glyphs.
  cairo_new_path(cr);
  for_each_glyph_contour(
      run, [&](gvertex<double> t_p) { cairo_move_to(cr, t_p.x, t_p.y); },
      [&](gvertex<double> t_p) { cairo_line_to(cr, t_p.x, t_p.y); },
      [&](gvertex<double> t_p0, gvertex<double> t_c, gvertex<double> t_p)
      {
        cairo_curve_to(cr, t_p0.x + 2.0 / 3 * (t_c.x - t_p0.x),
                       t_p0.y + 2.0 / 3 * (t_c.y - t_p0.y),
                       t_p.x + 2.0 / 3 * (t_c.x - t_p.x),
                       t_p.y + 2.0 / 3 * (t_c.y - t_p.y), t_p.x, t_p.y);
      },
      [&](gvertex<double> t_c1, gvertex<double> t_c2, gvertex<double> t_p)
      { cairo_curve_to(cr, t_c1.x, t_c1.y, t_c2.x, t_c2.y, t_p.x, t_p.y); },
      [&]() { cairo_close_path(cr); });
  fill();
  cairo_new_path(cr);
  cairo_restore(cr);
  for_each_glyph_image(*t_glyphs, [&](const Raster& t_raster) { visit(&t_raster); });
}

void RendererCairo::visit(const Circle* t_circle)
{
  const double radius = t_circle->radius > 0.5 ? t_circle->radius : 0.5;
  if (plain_state(t_circle->pattern) &&
      m_stamp.circle(t_circle->pos, radius, t_circle->fill, t_circle->line, m_clip->rect))
  {
    return;
  }
  cairo_new_path(cr);
  cairo_arc(cr, t_circle->pos.x, t_circle->pos.y, radius, 0.0, 2 * MATH_PI);

  if (set_fill(t_circle->fill, t_circle->pattern))
  {
    fill();
  }
  if (!color::transparent(t_circle->line.col) &&
      t_circle->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_circle->line);
    set_color(cr, t_circle->line.col);
    stroke();
  }
}

void RendererCairo::visit(const Line* t_line)
{
  if (color::transparent(t_line->line.col))
  {
    return;
  }
  cairo_new_path(cr);

  set_color(cr, t_line->line.col);
  set_linetype(cr, t_line->line);
  cairo_move_to(cr, t_line->orig.x, t_line->orig.y);
  cairo_line_to(cr, t_line->dest.x, t_line->dest.y);
  stroke();
}

void RendererCairo::visit(const Polyline* t_polyline)
{
  if (color::transparent(t_polyline->line.col))
  {
    return;
  }
  cairo_new_path(cr);

  set_color(cr, t_polyline->line.col);
  set_linetype(cr, t_polyline->line);

  for (auto it = t_polyline->points.begin(); it != t_polyline->points.end(); ++it)
  {
    if (it == t_polyline->points.begin())
    {
      cairo_move_to(cr, it->x, it->y);
    }
    else
    {
      cairo_line_to(cr, it->x, it->y);
    }
  }
  stroke();
}

void RendererCairo::visit(const Polygon* t_polygon)
{
  cairo_new_path(cr);
  for (auto it = t_polygon->points.begin(); it != t_polygon->points.end(); ++it)
  {
    if (it == t_polygon->points.begin())
    {
      cairo_move_to(cr, it->x, it->y);
    }
    else
    {
      cairo_line_to(cr, it->x, it->y);
    }
  }
  cairo_close_path(cr);

  if (set_fill(t_polygon->fill, t_polygon->pattern))
  {
    fill();
  }
  if (!color::transparent(t_polygon->line.col) &&
      t_polygon->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_polygon->line);
    set_color(cr, t_polygon->line.col);
    stroke();
  }
}

void RendererCairo::visit(const Path* t_path)
{
  cairo_new_path(cr);

  auto it_poly = t_path->nper.begin();
  std::size_t left = 0;
  for (auto it = t_path->points.begin(); it != t_path->points.end(); ++it)
  {
    if (left == 0)
    {
      left = (*it_poly) - 1;
      ++it_poly;
      cairo_move_to(cr, it->x, it->y);
    }
    else
    {
      --left;
      cairo_line_to(cr, it->x, it->y);
      if (left == 0)
      {
        cairo_close_path(cr);
      }
    }
  }

  if (set_fill(t_path->fill, t_path->pattern))
  {
    cairo_set_fill_rule(
        cr, t_path->winding ? CAIRO_FILL_RULE_WINDING : CAIRO_FILL_RULE_EVEN_ODD);
    fill();
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
  }
  if (!color::transparent(t_path->line.col) && t_path->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_path->line);
    set_color(cr, t_path->line.col);
    stroke();
  }
}

void RendererCairo::visit(const Raster* t_raster)
{
  const int src_w = t_raster->wh.x;
  const int src_h = t_raster->wh.y;
  if (src_w <= 0 || src_h <= 0 ||
      t_raster->raster.size() != static_cast<std::size_t>(src_w) * src_h)
  {
    return;
  }
  // Cairo image surfaces are limited to 32767 px per side: larger rasters
  // are downsampled (nearest neighbour).
  const int img_w = std::min(src_w, max_image_side);
  const int img_h = std::min(src_h, max_image_side);

  // A zero or non-finite scale puts cr into a sticky error state that blanks
  // everything drawn afterwards.
  const double sx = t_raster->rect.width / img_w;
  const double sy = t_raster->rect.height / img_h;
  if (!std::isfinite(sx) || !std::isfinite(sy) || sx == 0 || sy == 0 ||
      !std::isfinite(t_raster->rect.x) || !std::isfinite(t_raster->rect.y) ||
      !std::isfinite(t_raster->rot))
  {
    return;
  }

  const int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, img_w);
  if (stride <= 0)
  {
    return;
  }
  std::vector<unsigned char> imageData(static_cast<std::size_t>(stride) * img_h);

  // The R ABGR needs to be converted to a Cairo ARGB
  // AND values need to by premultiplied by alpha
  for (int y = 0; y < img_h; ++y)
  {
    const std::size_t src_row =
        static_cast<std::size_t>(static_cast<double>(y) * src_h / img_h) * src_w;
    unsigned char* row = imageData.data() + static_cast<std::size_t>(stride) * y;
    for (int x = 0; x < img_w; ++x)
    {
      const color_t col =
          t_raster->raster[src_row + static_cast<std::size_t>(static_cast<double>(x) *
                                                              src_w / img_w)];
      const color_t alpha = color::alpha(col);
      unsigned char* px = row + static_cast<std::size_t>(x) * 4;
      px[3] = static_cast<unsigned char>(alpha);
      px[2] = static_cast<unsigned char>(color::red(col) * alpha / color::byte_mask);
      px[1] = static_cast<unsigned char>(color::green(col) * alpha / color::byte_mask);
      px[0] = static_cast<unsigned char>(color::blue(col) * alpha / color::byte_mask);
    }
  }
  cairo_surface_t* image = cairo_image_surface_create_for_data(
      imageData.data(), CAIRO_FORMAT_ARGB32, img_w, img_h, stride);
  if (cairo_surface_status(image) != CAIRO_STATUS_SUCCESS)
  {
    cairo_surface_destroy(image);
    return;
  }

  cairo_save(cr);
  // R rotates about the bottom-left corner
  cairo_translate(cr, t_raster->rect.x, t_raster->rect.y + t_raster->rect.height);
  cairo_rotate(cr, -t_raster->rot * MATH_PI / 180);
  cairo_translate(cr, 0, -t_raster->rect.height);
  cairo_scale(cr, sx, sy);

  cairo_set_source_surface(cr, image, 0, 0);
  if (t_raster->interpolate)
  {
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
  }
  else
  {
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
  }

  cairo_new_path(cr);
  cairo_rectangle(cr, 0, 0, img_w, img_h);
  const bool masked = m_mask != nullptr && begin_mask(0, 0, img_w, img_h);
  if (m_mask != nullptr && !masked)
  {
    cairo_restore(cr);
    cairo_surface_destroy(image);
    return;
  }
  if (masked)
  {
    cairo_rectangle(cr, 0, 0, img_w, img_h);
  }
  // Before the clip is narrowed to the image: clear and source clear all of
  // the clip region, as R's Cairo device starts the shape's group first.
  const bool draw = begin_op();
  cairo_clip(cr);
  if (draw)
  {
    cairo_paint(cr);
    end_op();
  }
  if (masked)
  {
    end_mask();
  }

  cairo_restore(cr);
  cairo_surface_destroy(image);
}

void RendererCairo::visit(const StrokeFill* t_stroke_fill)
{
  cairo_new_path(cr);
  outline_path(*t_stroke_fill->path);
  if (set_fill(t_stroke_fill->fill, t_stroke_fill->pattern))
  {
    cairo_set_fill_rule(cr, t_stroke_fill->path->winding ? CAIRO_FILL_RULE_WINDING
                                                         : CAIRO_FILL_RULE_EVEN_ODD);
    fill();
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
  }
  if (!color::transparent(t_stroke_fill->line.col) &&
      t_stroke_fill->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_stroke_fill->line);
    set_color(cr, t_stroke_fill->line.col);
    stroke();
  }
  cairo_new_path(cr);
}

void RendererCairo::visit(const GroupUse* t_use)
{
  auto it = m_groups.find(t_use->group);
  if (it == m_groups.end())
  {
    // Drawing the group draws pages: keep the state of this one.
    const cairo_matrix_t page_matrix = m_page_matrix;
    const MaskPattern* mask = m_mask;
    it = m_groups.emplace(t_use->group, create_group(*t_use->group)).first;
    m_page_matrix = page_matrix;
    m_mask = mask;
  }
  draw_group(it->second, t_use->transform);
  if (m_group_uses == nullptr)
  {
    return;
  }
  const auto u = m_group_uses->find(t_use->group);
  if (u != m_group_uses->end() && --u->second == 0)
  {
    if (it->second.pattern != nullptr)
    {
      cairo_pattern_destroy(it->second.pattern);
    }
    m_groups.erase(it);
  }
}

// As R's Cairo device: the group is painted with the transformation, and
// with the operator in effect (over, or that of the group being drawn).
void RendererCairo::draw_group(const GroupPattern& t_group, const Transform& t_transform)
{
  const GroupPattern& g = t_group;
  const Transform& t = t_transform;
  if (g.pattern == nullptr)
  {
    return;
  }
  cairo_matrix_t m;
  cairo_matrix_init(&m, t.xx, t.yx, t.xy, t.yy, t.x0, t.y0);
  // A matrix Cairo can not invert puts cr into an error state.
  cairo_matrix_t inverse = m;
  if (!std::isfinite(t.xx) || !std::isfinite(t.yx) || !std::isfinite(t.xy) ||
      !std::isfinite(t.yy) || !std::isfinite(t.x0) || !std::isfinite(t.y0) ||
      cairo_matrix_invert(&inverse) != CAIRO_STATUS_SUCCESS)
  {
    return;
  }
  cairo_save(cr);
  cairo_transform(cr, &m);
  const bool masked = m_mask != nullptr && begin_mask(g.x0, g.y0, g.x1, g.y1);
  if (m_mask == nullptr || masked)
  {
    if (begin_op())
    {
      cairo_set_source(cr, g.pattern);
      cairo_paint(cr);
      end_op();
    }
    if (masked)
    {
      end_mask();
    }
  }
  cairo_restore(cr);
}

static cairo_operator_t cairo_op(Group::Op t_op)
{
  switch (t_op)
  {
    case Group::CLEAR:
      return CAIRO_OPERATOR_CLEAR;
    case Group::SOURCE:
      return CAIRO_OPERATOR_SOURCE;
    case Group::IN:
      return CAIRO_OPERATOR_IN;
    case Group::OUT:
      return CAIRO_OPERATOR_OUT;
    case Group::ATOP:
      return CAIRO_OPERATOR_ATOP;
    case Group::DEST:
      return CAIRO_OPERATOR_DEST;
    case Group::DEST_OVER:
      return CAIRO_OPERATOR_DEST_OVER;
    case Group::DEST_IN:
      return CAIRO_OPERATOR_DEST_IN;
    case Group::DEST_OUT:
      return CAIRO_OPERATOR_DEST_OUT;
    case Group::DEST_ATOP:
      return CAIRO_OPERATOR_DEST_ATOP;
    case Group::XOR:
      return CAIRO_OPERATOR_XOR;
    case Group::ADD:
      return CAIRO_OPERATOR_ADD;
    case Group::SATURATE:
      return CAIRO_OPERATOR_SATURATE;
    case Group::MULTIPLY:
      return CAIRO_OPERATOR_MULTIPLY;
    case Group::SCREEN:
      return CAIRO_OPERATOR_SCREEN;
    case Group::OVERLAY:
      return CAIRO_OPERATOR_OVERLAY;
    case Group::DARKEN:
      return CAIRO_OPERATOR_DARKEN;
    case Group::LIGHTEN:
      return CAIRO_OPERATOR_LIGHTEN;
    case Group::COLOR_DODGE:
      return CAIRO_OPERATOR_COLOR_DODGE;
    case Group::COLOR_BURN:
      return CAIRO_OPERATOR_COLOR_BURN;
    case Group::HARD_LIGHT:
      return CAIRO_OPERATOR_HARD_LIGHT;
    case Group::SOFT_LIGHT:
      return CAIRO_OPERATOR_SOFT_LIGHT;
    case Group::DIFFERENCE:
      return CAIRO_OPERATOR_DIFFERENCE;
    case Group::EXCLUSION:
      return CAIRO_OPERATOR_EXCLUSION;
    default:
      return CAIRO_OPERATOR_OVER;
  }
}

// True if a group with t_op is drawn in pixels on t_output: PDF has "over"
// and the blend modes, and Cairo writes each shape drawn with another
// operator as a fallback image of what it covers. PostScript can not
// composite at all; there Cairo's fallback images keep the transparency
// right (an image with alpha in a tiling pattern would come out opaque).
static bool pixel_group(cairo_surface_t* t_output, Group::Op t_op)
{
  return cairo_surface_get_type(t_output) == CAIRO_SURFACE_TYPE_PDF &&
         t_op != Group::OVER && !(t_op >= Group::MULTIPLY && t_op <= Group::EXCLUSION);
}

// What a group draws, as a pattern in page coordinates: as R's Cairo device
// (cairo_push_group()), the destination drawn with "over", then the source
// with the group's operator. Instead of a group the size of the page, the
// surface covers the box of the content, at the output's resolution, and is
// drawn once however often the page uses it. On vector output it is vector
// drawing too, but on PDF a group with an operator PDF lacks is drawn in
// pixels at Cairo's fallback resolution (at most max_mask_pixels), once,
// rather than leaving Cairo a fallback image for each shape.
RendererCairo::GroupPattern RendererCairo::create_group(const Group& t_group)
{
  GroupPattern r{nullptr, 0, 0, 0, 0};
  double box[4];
  content_box::group_box(t_group, box);
  if (!(box[2] > box[0]) || !(box[3] > box[1]))
  {
    // Draws nothing (also through unbounded operators where it is used).
    r.pattern = cairo_pattern_create_rgba(0, 0, 0, 0);
    return r;
  }
  r.x0 = box[0];
  r.y0 = box[1];
  r.x1 = box[2];
  r.y1 = box[3];
  // Units of the surface per page unit: those of the surface drawn on (more
  // than m_scale in a group or mask drawn in pixels on vector output).
  cairo_matrix_t ctm;
  cairo_get_matrix(cr, &ctm);
  double ppu = std::sqrt(std::fabs(ctm.xx * ctm.yy - ctm.xy * ctm.yx));
  if (!(ppu > 0) || !std::isfinite(ppu))
  {
    ppu = m_scale;
  }
  const bool pixels =
      cairo_surface_get_type(cairo_get_target(cr)) != CAIRO_SURFACE_TYPE_IMAGE &&
      pixel_group(surface, t_group.op);
  if (pixels)
  {
    double xppi = 0, yppi = 0;
    cairo_surface_get_fallback_resolution(surface, &xppi, &yppi);
    ppu = std::min(ppu * xppi / 72,
                   std::sqrt(max_mask_pixels / ((box[2] - box[0]) * (box[3] - box[1]))));
  }
  ppu = std::min(ppu, (max_image_side - 2) / std::max(box[2] - box[0], box[3] - box[1]));
  const double x0 = std::floor(box[0] * ppu);
  const double y0 = std::floor(box[1] * ppu);
  const int w = static_cast<int>(std::ceil(box[2] * ppu) - x0);
  const int h = static_cast<int>(std::ceil(box[3] * ppu) - y0);
  cairo_surface_t* target =
      pixels ? cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h)
             : cairo_surface_create_similar(cairo_get_target(cr),
                                            CAIRO_CONTENT_COLOR_ALPHA, w, h);
  if (cairo_surface_status(target) != CAIRO_STATUS_SUCCESS)
  {
    cairo_surface_destroy(target);
    return r;
  }
  cairo_t* outer = cr;
  cr = cairo_create(target);
  cairo_translate(cr, -x0, -y0);
  cairo_scale(cr, ppu, ppu);
  // Patterns and masks drawn for pixels are not reused for vector drawing.
  const pixel_cache cache(this, pixels);
  // Each page in a state of its own: render_page() leaves its last clip.
  if (t_group.destination)
  {
    cairo_save(cr);
    render_page(t_group.destination.get());
    cairo_restore(cr);
  }
  if (t_group.source)
  {
    cairo_save(cr);
    cairo_set_operator(cr, cairo_op(t_group.op));
    render_page(t_group.source.get());
    cairo_restore(cr);
  }
  const bool ok = cairo_status(cr) == CAIRO_STATUS_SUCCESS;
  cairo_destroy(cr);
  cr = outer;
  if (!ok)
  {
    cairo_surface_destroy(target);
    return r;
  }
  r.pattern = cairo_pattern_create_for_surface(target);
  cairo_surface_destroy(target);
  cairo_matrix_t m;
  cairo_matrix_init(&m, ppu, 0, 0, ppu, -x0, -y0);
  cairo_pattern_set_matrix(r.pattern, &m);
  if (cairo_pattern_status(r.pattern) != CAIRO_STATUS_SUCCESS)
  {
    cairo_pattern_destroy(r.pattern);
    r.pattern = nullptr;
  }
  return r;
}

void RendererCairo::free_patterns()
{
  for (const auto& entry : m_patterns)
  {
    if (entry.second != nullptr)
    {
      cairo_pattern_destroy(entry.second);
    }
  }
  m_patterns.clear();
  for (const auto& entry : m_masks)
  {
    if (entry.second.pattern != nullptr)
    {
      cairo_pattern_destroy(entry.second.pattern);
    }
  }
  m_masks.clear();
}

void RendererCairo::free_groups()
{
  for (const auto& entry : m_groups)
  {
    if (entry.second.pattern != nullptr)
    {
      cairo_pattern_destroy(entry.second.pattern);
    }
  }
  m_groups.clear();
}

RendererCairo::pixel_cache::pixel_cache(RendererCairo* t_renderer, bool t_active)
    : m_renderer(t_active ? t_renderer : nullptr)
{
  if (m_renderer != nullptr)
  {
    m_patterns.swap(m_renderer->m_patterns);
    m_masks.swap(m_renderer->m_masks);
  }
}

RendererCairo::pixel_cache::~pixel_cache()
{
  if (m_renderer != nullptr)
  {
    m_renderer->free_patterns();
    m_patterns.swap(m_renderer->m_patterns);
    m_masks.swap(m_renderer->m_masks);
  }
}

// TARGETS

static cairo_status_t cairowrite_fmt(void* closure, const unsigned char* data,
                                     unsigned int length)
{
  auto* os = static_cast<fmt::memory_buffer*>(closure);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  os->append(data, data + length);
  return CAIRO_STATUS_SUCCESS;
}

static cairo_status_t cairowrite_ucvec(void* closure, const unsigned char* data,
                                       unsigned int length)
{
  auto* render_data = static_cast<std::vector<unsigned char>*>(closure);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  render_data->insert(render_data->end(), data, data + length);
  return CAIRO_STATUS_SUCCESS;
}

// Pixel size of an image target, false if it is not a valid image size.
static bool image_size(const Page& t_page, double t_scale, int* t_width, int* t_height)
{
  const double w = t_page.size.x * t_scale;
  const double h = t_page.size.y * t_scale;
  if (!std::isfinite(w) || !std::isfinite(h) || w < 1 || h < 1 || w > max_image_side ||
      h > max_image_side)
  {
    return false;
  }
  *t_width = static_cast<int>(w);
  *t_height = static_cast<int>(h);
  return true;
}

static bool vector_size(const Page& t_page, double t_scale)
{
  const double w = t_page.size.x * t_scale;
  const double h = t_page.size.y * t_scale;
  return std::isfinite(w) && std::isfinite(h) && w > 0 && h > 0;
}

bool RendererCairo::draw(const Page& t_page, double t_scale)
{
  m_scale = t_scale;
  cr = cairo_create(surface);
  cairo_scale(cr, t_scale, t_scale);
  m_stamp.begin(surface, t_scale);
  render_page(&t_page);
  const bool ok = cairo_status(cr) == CAIRO_STATUS_SUCCESS;
  cairo_destroy(cr);
  cr = nullptr;
  free_patterns();
  free_groups();
  return ok;
}

// Finishes and destroys the surface; false if cairo reported an error.
bool RendererCairo::finish()
{
  cairo_surface_finish(surface);
  const bool ok = cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS;
  cairo_surface_destroy(surface);
  surface = nullptr;
  return ok;
}

void RendererCairoPng::render(const Page& t_page, double t_scale)
{
  m_render_data.clear();
  int width = 0;
  int height = 0;
  m_ok = image_size(t_page, t_scale, &width, &height);
  if (!m_ok)
  {
    return;
  }
  surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  m_ok = draw(t_page, t_scale) &&
         cairo_surface_write_to_png_stream(surface, cairowrite_ucvec, &m_render_data) ==
             CAIRO_STATUS_SUCCESS;
  m_ok = finish() && m_ok;
  if (!m_ok)
  {
    m_render_data.clear();
  }
}

void RendererCairoPng::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = m_render_data.data();
  *t_size = m_render_data.size();
}

void RendererCairoPngBase64::render(const Page& t_page, double t_scale)
{
  m_buf.clear();
  int width = 0;
  int height = 0;
  m_ok = image_size(t_page, t_scale, &width, &height);
  if (!m_ok)
  {
    return;
  }
  surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  std::vector<unsigned char> png_buf;
  m_ok = draw(t_page, t_scale) &&
         cairo_surface_write_to_png_stream(surface, cairowrite_ucvec, &png_buf) ==
             CAIRO_STATUS_SUCCESS;
  m_ok = finish() && m_ok;
  if (m_ok)
  {
    m_buf = base64_encode(png_buf.data(), png_buf.size());
    m_buf.insert(0, "data:image/png;base64,");  // potentially very expensive
  }
}

void RendererCairoPngBase64::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const unsigned char*>(m_buf.data());
  *t_size = m_buf.size();
}

void RendererCairoPdf::render(const Page& t_page, double t_scale)
{
  m_render_data.clear();
  m_ok = vector_size(t_page, t_scale);
  if (!m_ok)
  {
    return;
  }
  surface = cairo_pdf_surface_create_for_stream(
      cairowrite_ucvec, &m_render_data, t_page.size.x * t_scale, t_page.size.y * t_scale);
  m_ok = draw(t_page, t_scale);
  m_ok = finish() && m_ok;
  if (!m_ok)
  {
    m_render_data.clear();
  }
}

void RendererCairoPdf::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = m_render_data.data();
  *t_size = m_render_data.size();
}

void RendererCairoPs::render(const Page& t_page, double t_scale)
{
  m_os.clear();
  m_ok = vector_size(t_page, t_scale);
  if (!m_ok)
  {
    return;
  }
  surface = cairo_ps_surface_create_for_stream(
      cairowrite_fmt, &m_os, t_page.size.x * t_scale, t_page.size.y * t_scale);
  m_ok = draw(t_page, t_scale);
  m_ok = finish() && m_ok;
  if (!m_ok)
  {
    m_os.clear();
  }
}

void RendererCairoPs::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(m_os.data());
  *t_size = m_os.size();
}

void RendererCairoEps::render(const Page& t_page, double t_scale)
{
  m_os.clear();
  m_ok = vector_size(t_page, t_scale);
  if (!m_ok)
  {
    return;
  }
  surface = cairo_ps_surface_create_for_stream(
      cairowrite_fmt, &m_os, t_page.size.x * t_scale, t_page.size.y * t_scale);
  cairo_ps_surface_set_eps(surface, true);
  m_ok = draw(t_page, t_scale);
  m_ok = finish() && m_ok;
  if (!m_ok)
  {
    m_os.clear();
  }
}

void RendererCairoEps::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(m_os.data());
  *t_size = m_os.size();
}

#ifndef UNIGD_NO_TIFF

// see: https://research.cs.wisc.edu/graphics/Courses/638-f1999/libtiff_tutorial.htm
void RendererCairoTiff::render(const Page& t_page, double t_scale)
{
  m_render_data.clear();
  const int argb_size = 4;
  int width = 0;
  int height = 0;
  m_ok = image_size(t_page, t_scale, &width, &height);
  if (!m_ok)
  {
    return;
  }
  const int stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, width);
  if (stride <= 0)
  {
    m_ok = false;
    return;
  }

  std::vector<unsigned char> raw_buffer(static_cast<std::size_t>(stride) * height);
  surface = cairo_image_surface_create_for_data(raw_buffer.data(), CAIRO_FORMAT_ARGB32,
                                                width, height, stride);
  m_ok = draw(t_page, t_scale);
  if (m_ok)
  {
    cairo_surface_flush(surface);
  }
  m_ok = finish() && m_ok;
  if (!m_ok)
  {
    return;
  }

  std::ostringstream tiff_ostream;
  TIFF* tiff = TIFFStreamOpen("memory", &tiff_ostream);  // filename is ignored
  if (tiff == nullptr)
  {
    m_ok = false;
    return;
  }

  TIFFSetField(tiff, TIFFTAG_IMAGEWIDTH, width);
  TIFFSetField(tiff, TIFFTAG_IMAGELENGTH, height);
  TIFFSetField(tiff, TIFFTAG_SAMPLESPERPIXEL, argb_size);
  TIFFSetField(tiff, TIFFTAG_BITSPERSAMPLE, 8);
  TIFFSetField(tiff, TIFFTAG_ORIENTATION, ORIENTATION_TOPLEFT);
  TIFFSetField(tiff, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
  TIFFSetField(tiff, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);

  // Used to be COMPRESSION_DEFLATE but:
  // TIFFWriteDirectorySec: Warning, Creating TIFF with legacy Deflate codec identifier,
  // COMPRESSION_ADOBE_DEFLATE is more widely supported.
  TIFFSetField(tiff, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
  const uint16_t extras[] = {EXTRASAMPLE_ASSOCALPHA};
  TIFFSetField(tiff, TIFFTAG_EXTRASAMPLES, EXTRASAMPLE_ASSOCALPHA, extras);
  TIFFSetField(tiff, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tiff, width * argb_size));

  const std::size_t line_size = static_cast<std::size_t>(width) * argb_size;
  std::vector<unsigned char> line(line_size);
  for (int row = 0; row < height && m_ok; ++row)
  {
    const std::size_t row_offset = static_cast<std::size_t>(stride) * row;
    for (std::size_t x = 0; x < line_size; x += argb_size)
    {
      const std::size_t raw_offset = row_offset + x;
      line[x] = raw_buffer[raw_offset + 2];
      line[x + 1] = raw_buffer[raw_offset + 1];
      line[x + 2] = raw_buffer[raw_offset];
      line[x + 3] = raw_buffer[raw_offset + 3];
    }
    m_ok = TIFFWriteScanline(tiff, line.data(), row) >= 0;
  }

  TIFFClose(tiff);

  if (m_ok)
  {
    const auto out = tiff_ostream.str();
    m_render_data.assign(out.begin(), out.end());
  }
}

void RendererCairoTiff::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = m_render_data.data();
  *t_size = m_render_data.size();
}

#endif

}  // namespace renderers
}  // namespace unigd

#endif
