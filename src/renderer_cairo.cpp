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

// Implementation based on grDevices::cairo
// https://github.com/wch/r-source/blob/trunk/src/library/grDevices/src/cairo/cairoFns.c

namespace unigd
{
namespace renderers
{
constexpr double MATH_PI{3.14159265358979323846};

// Cairo image surfaces are limited to 32767 px per side.
constexpr int max_image_side = 32767;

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

inline void set_linetype(cairo_t* cr, const LineInfo& line)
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
        }
        dc.visit(this);
      });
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
  for_each_outline(
      *t_clip.path,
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
  cairo_set_fill_rule(
      cr, t_clip.path->winding ? CAIRO_FILL_RULE_WINDING : CAIRO_FILL_RULE_EVEN_ODD);
  cairo_clip(cr);
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
}

void RendererCairo::visit(const Rect* t_rect)
{
  cairo_new_path(cr);

  cairo_rectangle(cr, t_rect->rect.x, t_rect->rect.y, t_rect->rect.width,
                  t_rect->rect.height);

  if (set_fill(t_rect->fill, t_rect->pattern))
  {
    cairo_fill_preserve(cr);
  }
  if (!color::transparent(t_rect->line.col) && t_rect->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_rect->line);
    set_color(cr, t_rect->line.col);
    cairo_stroke(cr);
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
  for (const auto& p : pieces)
  {
    select(p);
    cairo_show_text(cr, p.str.c_str());
  }

  cairo_restore(cr);
}

void RendererCairo::visit(const Circle* t_circle)
{
  cairo_new_path(cr);
  cairo_arc(cr, t_circle->pos.x, t_circle->pos.y,
            (t_circle->radius > 0.5 ? t_circle->radius : 0.5), 0.0, 2 * MATH_PI);

  if (set_fill(t_circle->fill, t_circle->pattern))
  {
    cairo_fill_preserve(cr);
  }
  if (!color::transparent(t_circle->line.col) &&
      t_circle->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_circle->line);
    set_color(cr, t_circle->line.col);
    cairo_stroke(cr);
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
  cairo_stroke(cr);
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
  cairo_stroke(cr);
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
    cairo_fill_preserve(cr);
  }
  if (!color::transparent(t_polygon->line.col) &&
      t_polygon->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_polygon->line);
    set_color(cr, t_polygon->line.col);
    cairo_stroke(cr);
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
    cairo_fill_preserve(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
  }
  if (!color::transparent(t_path->line.col) && t_path->line.lty != LineInfo::LTY::BLANK)
  {
    set_linetype(cr, t_path->line);
    set_color(cr, t_path->line.col);
    cairo_stroke(cr);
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
  cairo_clip(cr);
  cairo_paint(cr);

  cairo_restore(cr);
  cairo_surface_destroy(image);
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
  render_page(&t_page);
  const bool ok = cairo_status(cr) == CAIRO_STATUS_SUCCESS;
  cairo_destroy(cr);
  cr = nullptr;
  for (const auto& entry : m_patterns)
  {
    if (entry.second != nullptr)
    {
      cairo_pattern_destroy(entry.second);
    }
  }
  m_patterns.clear();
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
