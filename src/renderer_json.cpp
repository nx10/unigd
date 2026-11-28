#include "renderer_json.h"

#include "base_64.h"

namespace unigd
{
namespace renderers
{
// Formatted in place, without temporary strings.
struct jcol
{
  color_t col;
};

struct jline
{
  const LineInfo& line;
};
}  // namespace renderers
}  // namespace unigd

// "#RRGGBB" if opaque, else "#RRGGBBAA".
template <>
struct fmt::formatter<unigd::renderers::jcol>
{
  constexpr auto parse(fmt::format_parse_context& t_ctx) { return t_ctx.begin(); }

  auto format(unigd::renderers::jcol t_c, fmt::format_context& t_ctx) const
  {
    namespace color = unigd::renderers::color;
    const auto alpha = color::alpha(t_c.col);
    if (alpha == color::byte_mask)
    {
      return fmt::format_to(t_ctx.out(), "#{:02X}{:02X}{:02X}", color::red(t_c.col),
                            color::green(t_c.col), color::blue(t_c.col));
    }
    return fmt::format_to(t_ctx.out(), "#{:02X}{:02X}{:02X}{:02X}", color::red(t_c.col),
                          color::green(t_c.col), color::blue(t_c.col), alpha);
  }
};

template <>
struct fmt::formatter<unigd::renderers::jline>
{
  constexpr auto parse(fmt::format_parse_context& t_ctx) { return t_ctx.begin(); }

  auto format(unigd::renderers::jline t_l, fmt::format_context& t_ctx) const
  {
    using unigd::renderers::jcol;
    using unigd::renderers::num;
    const auto& line = t_l.line;
    return fmt::format_to(
        t_ctx.out(),
        R""({{ "col": "{}", "lwd": {:.2f}, "lty": {}, "lend": {}, "ljoin": {}, "lmitre": {:.2f} }})"",
        jcol{line.col}, num(line.lwd), line.lty, static_cast<int>(line.lend),
        static_cast<int>(line.ljoin), num(line.lmitre));
  }
};

namespace unigd
{
namespace renderers
{

static inline jcol hexcol(color_t t_color)
{
  return {t_color};
}

// Quoted JSON string.
static inline void json_string(fmt::memory_buffer& os, std::string_view t_str)
{
  os.push_back('"');
  for (const char c : t_str)
  {
    switch (c)
    {
      case '"':
        fmt::format_to(std::back_inserter(os), "\\\"");
        break;
      case '\\':
        fmt::format_to(std::back_inserter(os), "\\\\");
        break;
      case '\b':
        fmt::format_to(std::back_inserter(os), "\\b");
        break;
      case '\f':
        fmt::format_to(std::back_inserter(os), "\\f");
        break;
      case '\n':
        fmt::format_to(std::back_inserter(os), "\\n");
        break;
      case '\r':
        fmt::format_to(std::back_inserter(os), "\\r");
        break;
      case '\t':
        fmt::format_to(std::back_inserter(os), "\\t");
        break;
      default:
        if (static_cast<unsigned char>(c) < 0x20)
        {
          fmt::format_to(std::back_inserter(os), "\\u{:04X}",
                         static_cast<unsigned int>(static_cast<unsigned char>(c)));
        }
        else
        {
          os.push_back(c);
        }
    }
  }
  os.push_back('"');
}

static inline jline json_lineinfo(const LineInfo& t_line)
{
  return {t_line};
}

static inline void json_verts(fmt::memory_buffer& os,
                              span<unigd::gvertex<double>> t_verts)
{
  fmt::format_to(std::back_inserter(os), "[");
  for (auto it = t_verts.begin(); it != t_verts.end(); ++it)
  {
    if (it != t_verts.begin())
    {
      fmt::format_to(std::back_inserter(os), ", ");
    }
    fmt::format_to(std::back_inserter(os), "[ {:.2f}, {:.2f} ]", num(it->x), num(it->y));
  }
  fmt::format_to(std::back_inserter(os), "]");
}

void RendererJSON::render(const Page& t_page, double t_scale)
{
  m_scale = t_scale;
  page(t_page);
}

void RendererJSON::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(os.begin());
  *t_size = os.size();
}

void RendererJSON::page(const Page& t_page)
{
  os.reserve((t_page.dcs.size() + t_page.cps.size()) * 160 + 512);
  fmt::format_to(
      std::back_inserter(os),
      "{{\n "
      R""("id": "{}", "w": {:.2f}, "h": {:.2f}, "scale": {:.2f}, "fill": "{}",)""
      "\n",
      t_page.id, num(t_page.size.x), num(t_page.size.y), num(m_scale),
      hexcol(t_page.fill));
  fmt::format_to(std::back_inserter(os), " \"clips\": [\n  ");
  for (auto it = t_page.cps.begin(); it != t_page.cps.end(); ++it)
  {
    if (it != t_page.cps.begin())
    {
      fmt::format_to(std::back_inserter(os), ",\n  ");
    }
    fmt::format_to(
        std::back_inserter(os),
        R""({{ "id": {}, "x": {:.2f}, "y": {:.2f}, "w": {:.2f}, "h": {:.2f} }})"", it->id,
        num(it->rect.x), num(it->rect.y), num(it->rect.width), num(it->rect.height));
  }

  fmt::format_to(std::back_inserter(os), "\n ],\n \"draw_calls\": [\n  ");
  bool first = true;
  for_each_draw_call(t_page.dcs,
                     [&](const DrawCall& dc)
                     {
                       if (!first)
                       {
                         fmt::format_to(std::back_inserter(os), ",\n  ");
                       }
                       first = false;
                       fmt::format_to(std::back_inserter(os), "{{ ");
                       dc.visit(this);
                       fmt::format_to(std::back_inserter(os), " }}");
                     });
  fmt::format_to(std::back_inserter(os), "\n ]\n}}");
}

void RendererJSON::visit(const Rect* t_rect)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "rect", "clip_id": {}, "x": {:.2f}, "y": {:.2f}, "w": {:.2f}, "h": {:.2f}, "fill": "{}", "line": {})"",
      t_rect->clip_id, num(t_rect->rect.x), num(t_rect->rect.y), num(t_rect->rect.width),
      num(t_rect->rect.height), hexcol(t_rect->fill), json_lineinfo(t_rect->line));
}

void RendererJSON::visit(const Text* t_text)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "text", "clip_id": {}, "x": {:.2f}, "y": {:.2f}, "rot": {:.2f}, "hadj": {:.2f}, "col": "{}", "str": )"",
      t_text->clip_id, num(t_text->pos.x), num(t_text->pos.y), num(t_text->rot),
      num(t_text->hadj), hexcol(t_text->col));
  json_string(os, t_text->str);
  fmt::format_to(std::back_inserter(os), R""(, "weight": {}, "features": )"",
                 t_text->text.weight);
  json_string(os, t_text->text.features);
  fmt::format_to(std::back_inserter(os), R""(, "font_family": )"");
  json_string(os, t_text->text.font_family);
  fmt::format_to(std::back_inserter(os),
                 R""(, "fontsize": {:.2f}, "italic": {}, "txtwidth_px": {:.2f})"",
                 num(t_text->text.fontsize), t_text->text.italic,
                 num(t_text->text.txtwidth_px));
}

void RendererJSON::visit(const Circle* t_circle)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "circle", "clip_id": {}, "x": {:.2f}, "y": {:.2f}, "r": {:.2f}, "fill": "{}", "line": {})"",
      t_circle->clip_id, num(t_circle->pos.x), num(t_circle->pos.y),
      num(t_circle->radius), hexcol(t_circle->fill), json_lineinfo(t_circle->line));
}

void RendererJSON::visit(const Line* t_line)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "line", "clip_id": {}, "x0": {:.2f}, "y0": {:.2f}, "x1": {:.2f}, "y1": {:.2f}, "line": {})"",
      t_line->clip_id, num(t_line->orig.x), num(t_line->orig.y), num(t_line->dest.x),
      num(t_line->dest.y), json_lineinfo(t_line->line));
}

void RendererJSON::visit(const Polyline* t_polyline)
{
  fmt::format_to(std::back_inserter(os),
                 R""("type": "polyline", "clip_id": {}, "line": {}, "points": )"",
                 t_polyline->clip_id, json_lineinfo(t_polyline->line));
  json_verts(os, t_polyline->points);
}

void RendererJSON::visit(const Polygon* t_polygon)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "polygon", "clip_id": {}, "fill": "{}", "line": {}, "points": )"",
      t_polygon->clip_id, hexcol(t_polygon->fill), json_lineinfo(t_polygon->line));
  json_verts(os, t_polygon->points);
}

void RendererJSON::visit(const Path* t_path)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "path", "clip_id": {}, "fill": "{}", "rule": "{}", "line": {}, "nper": )"",
      t_path->clip_id, hexcol(t_path->fill), t_path->winding ? "winding" : "evenodd",
      json_lineinfo(t_path->line));

  fmt::format_to(std::back_inserter(os), "[");
  for (auto it = t_path->nper.begin(); it != t_path->nper.end(); ++it)
  {
    if (it != t_path->nper.begin())
    {
      fmt::format_to(std::back_inserter(os), ", ");
    }
    fmt::format_to(std::back_inserter(os), "{}", *it);
  }
  fmt::format_to(std::back_inserter(os), R""(], "points": )"");
  json_verts(os, t_path->points);
}

void RendererJSON::visit(const Raster* t_raster)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "raster", "clip_id": {}, "x": {:.2f}, "y": {:.2f}, "w": {:.2f}, "h": {:.2f}, "rot": {:.2f}, "interpolate": {}, "raster": {{ "w": {}, "h": {}, "data": "{}" }})"",
      t_raster->clip_id, num(t_raster->rect.x), num(t_raster->rect.y),
      num(t_raster->rect.width), num(t_raster->rect.height), num(t_raster->rot),
      t_raster->interpolate, t_raster->wh.x, t_raster->wh.y, raster_base64(*t_raster));
}

}  // namespace renderers
}  // namespace unigd
