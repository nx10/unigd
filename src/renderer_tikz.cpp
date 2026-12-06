#include "renderer_tikz.h"

#include <cmath>

namespace unigd
{
namespace renderers
{
static inline void write_tex_escaped(fmt::memory_buffer& os, std::string_view text)
{
  for (const char& c : text)
  {
    switch (c)
    {
      case '&':
        fmt::format_to(std::back_inserter(os), "\\&");
        break;
      case '%':
        fmt::format_to(std::back_inserter(os), "\\%");
        break;
      case '$':
        fmt::format_to(std::back_inserter(os), "\\$");
        break;
      case '#':
        fmt::format_to(std::back_inserter(os), "\\#");
        break;
      case '_':
        fmt::format_to(std::back_inserter(os), "\\_");
        break;
      case '{':
        fmt::format_to(std::back_inserter(os), "\\{{");
        break;
      case '}':
        fmt::format_to(std::back_inserter(os), "\\}}");
        break;
      case '~':
        fmt::format_to(std::back_inserter(os), "\\textasciitilde{{}}");
        break;
      case '^':
        fmt::format_to(std::back_inserter(os), "\\textasciicircum{{}}");
        break;
      case '\\':
        fmt::format_to(std::back_inserter(os), "\\textbackslash{{}}");
        break;
      default:
        fmt::format_to(std::back_inserter(os), "{}", c);
    }
  }
}

static inline void tex_xcolor_rgb(fmt::memory_buffer& os, color_t col)
{
  fmt::format_to(std::back_inserter(os), "{{rgb,255:red,{}; green,{}; blue,{}}}",
                 color::red(col), color::green(col), color::blue(col));
}

static inline void tex_fill_or_omit(fmt::memory_buffer& os, color_t col)
{
  auto alpha = color::alpha(col);
  if (alpha != 0)
  {
    fmt::format_to(std::back_inserter(os), "fill=");
    tex_xcolor_rgb(os, col);
    fmt::format_to(std::back_inserter(os), ",");
    if (alpha != color::byte_mask)
    {
      fmt::format_to(std::back_inserter(os), "fill opacity={:.2f},",
                     alpha / (double)color::byte_mask);
    }
  }
}

// TikZ has no fill patterns: gradients fill with the mean of their stop
// colours, tiling patterns do not fill.
static inline color_t fallback_fill(color_t t_fill, const Pattern* t_pattern)
{
  if (t_pattern == nullptr)
  {
    return t_fill;
  }
  if (t_pattern->stops.empty())
  {
    return color::rgba(255, 255, 255, 0);
  }
  double r = 0, g = 0, b = 0, a = 0;
  for (const auto& stop : t_pattern->stops)
  {
    r += color::red(stop.col);
    g += color::green(stop.col);
    b += color::blue(stop.col);
    a += color::alpha(stop.col);
  }
  const double n = static_cast<double>(t_pattern->stops.size());
  return color::rgba(
      static_cast<color_t>(std::lround(r / n)), static_cast<color_t>(std::lround(g / n)),
      static_cast<color_t>(std::lround(b / n)), static_cast<color_t>(std::lround(a / n)));
}

static inline void tex_lineinfo(fmt::memory_buffer& os, const LineInfo& line)
{
  // 1 lwd = 1/96", but units in rest of document are 1/72"
  fmt::format_to(std::back_inserter(os), "line width={:.2f}bp", line.lwd / 96.0 * 72);

  if (line.col != color::rgba(0, 0, 0, 255))
  {
    int alpha = color::alpha(line.col);
    if (alpha == 0)
    {
      fmt::format_to(std::back_inserter(os), ",draw=none");
    }
    else
    {
      fmt::format_to(std::back_inserter(os), ",draw=");
      tex_xcolor_rgb(os, line.col);
      if (alpha != 255)
      {
        fmt::format_to(std::back_inserter(os), ",draw opacity={:.2f}", alpha / 255.0);
      }
    }
  }

  // Set line pattern type
  int lty = line.lty;
  switch (lty)
  {
    case LineInfo::LTY::BLANK:  // never called: blank lines never get to this point
    case LineInfo::LTY::SOLID:  // default svg setting, so don't need to write out
      break;
    default:
    {
      // For details
      // https://github.com/wch/r-source/blob/trunk/src/include/R_ext/GraphicsEngine.h#L337
      // Dash lengths scale with lwd (not below 1), like R's cairo devices.
      const double unit = ((line.lwd > 1) ? line.lwd : 1) / 96.0 * 72;
      fmt::format_to(std::back_inserter(os), ",dash pattern=on {:.2f}bp",
                     (lty & 15) * unit);
      lty = lty >> 4;
      // Remaining numbers
      for (int i = 1; i < 8 && lty & 15; i++)
      {
        fmt::format_to(std::back_inserter(os), " {} {:.2f}bp",
                       (i % 2 == 0) ? "on" : "off", (lty & 15) * unit);
        lty = lty >> 4;
      }
      break;
    }
  }

  // Set line end shape (round is the picture default)
  switch (line.lend)
  {
    case LineInfo::GC_BUTT_CAP:
      fmt::format_to(std::back_inserter(os), ",line cap=butt");
      break;
    case LineInfo::GC_SQUARE_CAP:
      fmt::format_to(std::back_inserter(os), ",line cap=rect");
      break;
    default:
      break;
  }

  // Set line join shape (round is the picture default)
  switch (line.ljoin)
  {
    case LineInfo::GC_BEVEL_JOIN:
      fmt::format_to(std::back_inserter(os), ",line join=bevel");
      break;
    case LineInfo::GC_MITRE_JOIN:
      fmt::format_to(std::back_inserter(os), ",line join=miter");
      if (std::fabs(line.lmitre - 10.0) > 1e-3)
      {
        fmt::format_to(std::back_inserter(os), ",miter limit={:.2f}", line.lmitre);
      }
      break;
    default:
      break;
  }
}

// Scope that clips to a clip rectangle or path. Paths are the outlines of
// their shapes as one path, as in R's Cairo device; an empty one clips
// everything. \clip takes no options: the fill rule is the scope's, and an
// inner scope resets it for what is drawn.
static bool evenodd_clip(const Clip& t_clip)
{
  return t_clip.path && !t_clip.path->winding;
}

// The outlines of t_path as one TikZ path; false if there are none.
static bool write_outlines(fmt::memory_buffer& os, const ClipPath& t_path)
{
  bool empty = true;
  for_each_outline(
      t_path,
      [&](gvertex<double> t_c, double t_r)
      {
        fmt::format_to(std::back_inserter(os), " ({:.2f},{:.2f}) circle ({:.2f})", t_c.x,
                       t_c.y, t_r > 0.5 ? t_r : 0.5);
        empty = false;
      },
      [&](span<gvertex<double>> t_points, bool t_closed)
      {
        for (std::size_t i = 0; i < t_points.size(); ++i)
        {
          fmt::format_to(std::back_inserter(os), "{}({:.2f},{:.2f})",
                         i == 0 ? " " : " -- ", t_points[i].x, t_points[i].y);
          empty = false;
        }
        if (t_closed && !t_points.empty())
        {
          fmt::format_to(std::back_inserter(os), " -- cycle");
        }
      });
  return !empty;
}

static void begin_clip_scope(fmt::memory_buffer& os, const Clip& t_clip)
{
  if (!t_clip.path)
  {
    fmt::format_to(std::back_inserter(os),
                   R""(\begin{{scope}}\clip ({:.2f},{:.2f}) rectangle ({:.2f},{:.2f});)""
                   "\n",
                   t_clip.rect.x, t_clip.rect.y, t_clip.rect.x + t_clip.rect.width,
                   t_clip.rect.y + t_clip.rect.height);
    return;
  }
  fmt::format_to(std::back_inserter(os), R""(\begin{{scope}}{}\clip)"",
                 t_clip.path->winding ? "" : "[even odd rule]");
  if (!write_outlines(os, *t_clip.path))
  {
    fmt::format_to(std::back_inserter(os), " (0,0) rectangle (0,0)");
  }
  fmt::format_to(std::back_inserter(os), ";\n");
  if (evenodd_clip(t_clip))
  {
    fmt::format_to(std::back_inserter(os), R""(\begin{{scope}}[nonzero rule])""
                                           "\n");
  }
}

static void end_clip_scope(fmt::memory_buffer& os, const Clip& t_clip)
{
  if (evenodd_clip(t_clip))
  {
    fmt::format_to(std::back_inserter(os), R""(\end{{scope}})"");
  }
  fmt::format_to(std::back_inserter(os), R""(\end{{scope}})"");
}

void RendererTikZ::render(const Page& t_page, double t_scale)
{
  m_scale = t_scale;
  page(t_page);
}

void RendererTikZ::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(os.begin());
  *t_size = os.size();
}

void RendererTikZ::page(const Page& t_page)
{
  fmt::format_to(
      std::back_inserter(os),
      R""(\begin{{tikzpicture}}[x=1bp,y=-1bp,scale={:.2f},line cap=round,line join=round])""
      "\n",
      m_scale);

  auto bg_alpha = color::alpha(t_page.fill);
  if (bg_alpha != 0)
  {
    fmt::format_to(std::back_inserter(os), R""(\fill[fill=)"");
    tex_xcolor_rgb(os, t_page.fill);
    if (bg_alpha != color::byte_mask)
    {
      fmt::format_to(std::back_inserter(os), ",fill opacity={:.2f}",
                     color::byte_frac(bg_alpha));
    }
    fmt::format_to(std::back_inserter(os),
                   R""(] (0,0) rectangle ({:.2f},{:.2f});)""
                   "\n",
                   t_page.size.x, t_page.size.y);
  }

  draw_calls(t_page);
  fmt::format_to(std::back_inserter(os),
                 "\n"
                 R""(\end{{tikzpicture}})"");
}

void RendererTikZ::draw_calls(const Page& t_page)
{
  const auto& first_clip = t_page.cps.front();
  begin_clip_scope(os, first_clip);
  const Clip* last_clip = &first_clip;
  bool first = true;
  for_each_draw_call(t_page.dcs,
                     [&](const DrawCall& dc)
                     {
                       if (!first)
                       {
                         fmt::format_to(std::back_inserter(os), "\n");
                       }
                       first = false;
                       if (dc.clip_id != last_clip->id)
                       {
                         const auto& next_clip = *std::find_if(
                             t_page.cps.begin(), t_page.cps.end(),
                             [&](const Clip& clip) { return clip.id == dc.clip_id; });
                         end_clip_scope(os, *last_clip);
                         begin_clip_scope(os, next_clip);
                         last_clip = &next_clip;
                       }
                       // Masks are left out: masked draw calls are drawn
                       // unmasked, as R draws on devices without masks.
                       dc.visit(this);
                     });
  fmt::format_to(std::back_inserter(os), "\n");
  end_clip_scope(os, *last_clip);
}

void RendererTikZ::visit(const Rect* t_rect)
{
  fmt::format_to(std::back_inserter(os), R""(\draw[)"");
  tex_fill_or_omit(os, fallback_fill(t_rect->fill, t_rect->pattern));
  tex_lineinfo(os, t_rect->line);
  fmt::format_to(std::back_inserter(os),
                 R""(] ({:.2f},{:.2f}) rectangle ({:.2f},{:.2f});)"", t_rect->rect.x,
                 t_rect->rect.y, t_rect->rect.x + t_rect->rect.width,
                 t_rect->rect.y + t_rect->rect.height);
}

void RendererTikZ::visit(const Text* t_text)
{
  fmt::format_to(std::back_inserter(os), R""(\node[text=)"");
  tex_xcolor_rgb(os, t_text->col);
  if (!color::opaque(t_text->col))
  {
    fmt::format_to(std::back_inserter(os), ",text opacity={:.2f}",
                   color::alpha(t_text->col) / 255.0);
  }

  if (t_text->rot != 0)
  {
    fmt::format_to(std::back_inserter(os), R""(,rotate={:.2f})"", t_text->rot);
  }

  fmt::format_to(std::back_inserter(os), ",anchor=");

  if (std::fabs(t_text->hadj - 0.5) < 0.1)
  {
    fmt::format_to(std::back_inserter(os), "base");
  }
  else if (std::fabs(t_text->hadj - 1) < 0.1)
  {
    fmt::format_to(std::back_inserter(os), "base east");
  }
  else
  {
    fmt::format_to(std::back_inserter(os), "base west");
  }

  fmt::format_to(
      std::back_inserter(os),
      R""(,inner sep=0pt, outer sep=0pt, scale={:.2f}] at ({:.2f},{:.2f}) {{\fontsize{{{:.2f}bp}}{{\baselineskip}}\selectfont )"",
      m_scale, t_text->pos.x, t_text->pos.y, t_text->text.fontsize);
  write_tex_escaped(os, t_text->str);
  fmt::format_to(std::back_inserter(os), R""(}};)"");
}

void RendererTikZ::visit(const Circle* t_circle)
{
  fmt::format_to(std::back_inserter(os), R""(\draw[)"");
  tex_fill_or_omit(os, fallback_fill(t_circle->fill, t_circle->pattern));
  tex_lineinfo(os, t_circle->line);
  fmt::format_to(std::back_inserter(os), R""(] ({:.2f},{:.2f}) circle ({:.2f});)"",
                 t_circle->pos.x, t_circle->pos.y, t_circle->radius);
}

void RendererTikZ::visit(const Line* t_line)
{
  fmt::format_to(std::back_inserter(os), R""(\draw[)"");
  tex_lineinfo(os, t_line->line);
  fmt::format_to(std::back_inserter(os), R""(] ({:.2f},{:.2f}) -- ({:.2f},{:.2f});)"",
                 t_line->orig.x, t_line->orig.y, t_line->dest.x, t_line->dest.y);
}

void RendererTikZ::visit(const Polyline* t_polyline)
{
  fmt::format_to(std::back_inserter(os), R""(\draw[)"");
  tex_lineinfo(os, t_polyline->line);
  fmt::format_to(std::back_inserter(os), R""(] )"");
  for (auto it = t_polyline->points.begin(); it != t_polyline->points.end(); ++it)
  {
    if (it != t_polyline->points.begin())
    {
      fmt::format_to(std::back_inserter(os), " -- ");
    }
    fmt::format_to(std::back_inserter(os), "({:.2f},{:.2f})", it->x, it->y);
  }
  fmt::format_to(std::back_inserter(os), ";");
}

void RendererTikZ::visit(const Polygon* t_polygon)
{
  fmt::format_to(std::back_inserter(os), R""(\draw[)"");
  tex_fill_or_omit(os, fallback_fill(t_polygon->fill, t_polygon->pattern));
  tex_lineinfo(os, t_polygon->line);
  fmt::format_to(std::back_inserter(os), R""(] )"");
  for (auto it = t_polygon->points.begin(); it != t_polygon->points.end(); ++it)
  {
    fmt::format_to(std::back_inserter(os), "({:.2f},{:.2f}) -- ", it->x, it->y);
  }
  fmt::format_to(std::back_inserter(os), "cycle;");
}

void RendererTikZ::visit(const Path* t_path)
{
  fmt::format_to(std::back_inserter(os), R""(\draw[)"");
  if (!t_path->winding)
  {
    fmt::format_to(std::back_inserter(os), "even odd rule,");
  }
  tex_fill_or_omit(os, fallback_fill(t_path->fill, t_path->pattern));
  tex_lineinfo(os, t_path->line);
  fmt::format_to(std::back_inserter(os), R""(] )"");
  auto it_poly = t_path->nper.begin();
  std::size_t left = 0;
  for (auto it = t_path->points.begin(); it != t_path->points.end(); ++it)
  {
    if (left == 0)
    {
      left = (*it_poly) - 1;
      ++it_poly;
      fmt::format_to(std::back_inserter(os), "({:.2f},{:.2f})", it->x, it->y);
    }
    else
    {
      --left;
      fmt::format_to(std::back_inserter(os), " -- ({:.2f},{:.2f})", it->x, it->y);

      if (left == 0)
      {
        fmt::format_to(std::back_inserter(os), " -- cycle ");
      }
    }
  }
  fmt::format_to(std::back_inserter(os), ";");
}

void RendererTikZ::visit(const StrokeFill* t_stroke_fill)
{
  fmt::memory_buffer path;
  if (!write_outlines(path, *t_stroke_fill->path))
  {
    return;
  }
  fmt::format_to(std::back_inserter(os), R""(\draw[)"");
  if (!t_stroke_fill->path->winding)
  {
    fmt::format_to(std::back_inserter(os), "even odd rule,");
  }
  tex_fill_or_omit(os, fallback_fill(t_stroke_fill->fill, t_stroke_fill->pattern));
  tex_lineinfo(os, t_stroke_fill->line);
  fmt::format_to(std::back_inserter(os), "]{};",
                 std::string_view(path.data(), path.size()));
}

// The group's content in a scope that transforms the canvas (strokes and text
// too, as R's Cairo device). TikZ has no compositing operators: see
// fallback_layers().
void RendererTikZ::visit(const GroupUse* t_use)
{
  const Page* dst = nullptr;
  const Page* src = nullptr;
  fallback_layers(*t_use->group, &dst, &src);
  if (dst == nullptr && src == nullptr)
  {
    return;
  }
  // The picture's y axis points up: flip the transformation's (no -0).
  const auto& t = t_use->transform;
  const auto neg = [](double t_v)
  {
    return t_v == 0 ? 0.0 : -t_v;
  };
  fmt::format_to(
      std::back_inserter(os),
      R""(\begin{{scope}}[transform canvas={{cm={{{:.4f},{:.4f},{:.4f},{:.4f},({:.2f},{:.2f})}}}}])""
      "\n",
      t.xx, neg(t.yx), neg(t.xy), t.yy, t.x0, t.y0);
  for (const Page* p : {dst, src})
  {
    if (p != nullptr)
    {
      draw_calls(*p);
      fmt::format_to(std::back_inserter(os), "\n");
    }
  }
  fmt::format_to(std::back_inserter(os), R""(\end{{scope}})"");
}

// The glyph outlines, filled (without the font). Bitmap glyphs are left out,
// as rasters are.
void RendererTikZ::visit(const Glyphs* t_glyphs)
{
  if (color::transparent(t_glyphs->col))
  {
    return;
  }
  fmt::memory_buffer path;
  const auto point = [&](const char* t_sep, gvertex<double> t_p)
  {
    fmt::format_to(std::back_inserter(path), "{}({:.2f},{:.2f})", t_sep, t_p.x, t_p.y);
  };
  const auto cubic = [&](gvertex<double> t_c1, gvertex<double> t_c2, gvertex<double> t_p)
  {
    point(" .. controls ", t_c1);
    point(" and ", t_c2);
    point(" .. ", t_p);
  };
  for_each_glyph_contour(
      *t_glyphs->run, [&](gvertex<double> t_p) { point(" ", t_p); },
      [&](gvertex<double> t_p) { point(" -- ", t_p); },
      [&](gvertex<double> t_p0, gvertex<double> t_c, gvertex<double> t_p)
      {
        cubic({t_p0.x + 2.0 / 3 * (t_c.x - t_p0.x), t_p0.y + 2.0 / 3 * (t_c.y - t_p0.y)},
              {t_p.x + 2.0 / 3 * (t_c.x - t_p.x), t_p.y + 2.0 / 3 * (t_c.y - t_p.y)},
              t_p);
      },
      cubic, [&]() { fmt::format_to(std::back_inserter(path), " -- cycle"); });
  if (path.size() == 0)
  {
    return;
  }
  fmt::format_to(std::back_inserter(os), R""(\fill[)"");
  tex_fill_or_omit(os, t_glyphs->col);
  fmt::format_to(std::back_inserter(os), "draw=none]{};",
                 std::string_view(path.data(), path.size()));
}

void RendererTikZ::visit(const Raster* t_raster)
{
  fmt::format_to(std::back_inserter(os),
                 R""(% WARNING: TikZ raster image drawing not yet supported.)"");
}

}  // namespace renderers
}  // namespace unigd
