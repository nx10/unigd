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
  draw_calls(t_page, " ");
  fmt::format_to(std::back_inserter(os), "\n}}");
}

static const char* json_extend(Pattern::Extend t_extend)
{
  switch (t_extend)
  {
    case Pattern::REPEAT:
      return "repeat";
    case Pattern::REFLECT:
      return "reflect";
    case Pattern::NONE:
      return "none";
    default:
      return "pad";
  }
}

// Clips (with their paths), patterns, masks and groups (if any) and draw
// calls of a page, tile, mask or group.
void RendererJSON::draw_calls(const Page& t_page, const char* t_indent)
{
  fmt::format_to(std::back_inserter(os), "{}\"clips\": [\n {}", t_indent, t_indent);
  for (auto it = t_page.cps.begin(); it != t_page.cps.end(); ++it)
  {
    if (it != t_page.cps.begin())
    {
      fmt::format_to(std::back_inserter(os), ",\n {}", t_indent);
    }
    fmt::format_to(std::back_inserter(os),
                   R""({{ "id": {}, "x": {:.2f}, "y": {:.2f}, "w": {:.2f}, "h": {:.2f})"",
                   it->id, num(it->rect.x), num(it->rect.y), num(it->rect.width),
                   num(it->rect.height));
    if (it->path)
    {
      outlines(*it->path, t_indent);
    }
    fmt::format_to(std::back_inserter(os), " }}");
  }
  fmt::format_to(std::back_inserter(os), "\n{}],\n", t_indent);
  if (!t_page.dcs.patterns().empty())
  {
    patterns(t_page.dcs, t_indent);
  }
  if (!t_page.dcs.masks().empty())
  {
    masks(t_page.dcs, t_indent);
  }
  if (!t_page.dcs.groups().empty())
  {
    groups(t_page.dcs, t_indent);
  }

  fmt::format_to(std::back_inserter(os), "{}\"draw_calls\": [\n {}", t_indent, t_indent);
  auto outer = std::move(m_pattern_index);
  m_pattern_index.clear();
  for (std::size_t i = 0; i < t_page.dcs.patterns().size(); ++i)
  {
    m_pattern_index.emplace(t_page.dcs.patterns()[i].get(), i);
  }
  auto outer_masks = std::move(m_mask_index);
  m_mask_index.clear();
  for (std::size_t i = 0; i < t_page.dcs.masks().size(); ++i)
  {
    m_mask_index.emplace(t_page.dcs.masks()[i].get(), i);
  }
  auto outer_groups = std::move(m_group_index);
  m_group_index.clear();
  for (std::size_t i = 0; i < t_page.dcs.groups().size(); ++i)
  {
    m_group_index.emplace(t_page.dcs.groups()[i].get(), i);
  }
  bool first = true;
  for_each_draw_call(
      t_page.dcs,
      [&](const DrawCall& dc)
      {
        if (!first)
        {
          fmt::format_to(std::back_inserter(os), ",\n {}", t_indent);
        }
        first = false;
        fmt::format_to(std::back_inserter(os), "{{ ");
        dc.visit(this);
        const auto it =
            dc.mask != nullptr ? m_mask_index.find(dc.mask) : m_mask_index.end();
        if (it != m_mask_index.end())
        {
          fmt::format_to(std::back_inserter(os), R""(, "mask": {})"", it->second);
        }
        fmt::format_to(std::back_inserter(os), " }}");
      });
  m_pattern_index = std::move(outer);
  m_mask_index = std::move(outer_masks);
  m_group_index = std::move(outer_groups);
  fmt::format_to(std::back_inserter(os), "\n{}]", t_indent);
}

// The "path" of a clip: its rule and outlines (circles, polygons and open
// polylines; the subpaths of a path are polygons).
void RendererJSON::outlines(const ClipPath& t_path, const char* t_indent)
{
  fmt::format_to(std::back_inserter(os), R""(, "path": {{ "rule": "{}", "outlines": [)"",
                 t_path.winding ? "winding" : "evenodd");
  bool first = true;
  const auto next = [&]()
  {
    fmt::format_to(std::back_inserter(os), "{}\n {}   ", first ? "" : ",", t_indent);
    first = false;
  };
  for_each_outline(
      t_path,
      [&](gvertex<double> t_c, double t_r)
      {
        next();
        fmt::format_to(
            std::back_inserter(os),
            R""({{ "type": "circle", "x": {:.2f}, "y": {:.2f}, "r": {:.2f} }})"",
            num(t_c.x), num(t_c.y), num(t_r));
      },
      [&](span<gvertex<double>> t_points, bool t_closed)
      {
        next();
        fmt::format_to(std::back_inserter(os), R""({{ "type": "{}", "points": )"",
                       t_closed ? "polygon" : "polyline");
        json_verts(os, t_points);
        fmt::format_to(std::back_inserter(os), " }}");
      });
  fmt::format_to(std::back_inserter(os), "\n {}   ] }}", t_indent);
}

void RendererJSON::patterns(const DrawStream& t_dcs, const char* t_indent)
{
  const std::string inner = std::string(t_indent) + "   ";
  fmt::format_to(std::back_inserter(os), "{}\"patterns\": [\n {}", t_indent, t_indent);
  const auto& ps = t_dcs.patterns();
  for (std::size_t i = 0; i < ps.size(); ++i)
  {
    const Pattern& p = *ps[i];
    if (i > 0)
    {
      fmt::format_to(std::back_inserter(os), ",\n {}", t_indent);
    }
    switch (p.type)
    {
      case Pattern::LINEAR_GRADIENT:
        fmt::format_to(
            std::back_inserter(os),
            R""({{ "id": {}, "type": "linear_gradient", "x1": {:.2f}, "y1": {:.2f}, "x2": {:.2f}, "y2": {:.2f}, )"",
            i, num(p.p1.x), num(p.p1.y), num(p.p2.x), num(p.p2.y));
        break;
      case Pattern::RADIAL_GRADIENT:
        fmt::format_to(
            std::back_inserter(os),
            R""({{ "id": {}, "type": "radial_gradient", "cx1": {:.2f}, "cy1": {:.2f}, "r1": {:.2f}, "cx2": {:.2f}, "cy2": {:.2f}, "r2": {:.2f}, )"",
            i, num(p.p1.x), num(p.p1.y), num(p.r1), num(p.p2.x), num(p.p2.y), num(p.r2));
        break;
      case Pattern::TILING:
        fmt::format_to(
            std::back_inserter(os),
            R""({{ "id": {}, "type": "tiling", "x": {:.2f}, "y": {:.2f}, "w": {:.2f}, "h": {:.2f}, "extend": "{}")"",
            i, num(p.tile.x), num(p.tile.y), num(p.tile.width), num(p.tile.height),
            json_extend(p.extend));
        if (p.content)
        {
          fmt::format_to(std::back_inserter(os), ",\n");
          draw_calls(*p.content, inner.c_str());
        }
        fmt::format_to(std::back_inserter(os), " }}");
        continue;
    }
    fmt::format_to(std::back_inserter(os), R""("extend": "{}", "stops": [)"",
                   json_extend(p.extend));
    for (std::size_t k = 0; k < p.stops.size(); ++k)
    {
      fmt::format_to(std::back_inserter(os), R""({}{{ "offset": {:.4f}, "col": "{}" }})"",
                     k > 0 ? ", " : " ", num(p.stops[k].offset), hexcol(p.stops[k].col));
    }
    fmt::format_to(std::back_inserter(os), " ] }}");
  }
  fmt::format_to(std::back_inserter(os), "\n{}],\n", t_indent);
}

// Masks: their type and content, like a page.
void RendererJSON::masks(const DrawStream& t_dcs, const char* t_indent)
{
  const std::string inner = std::string(t_indent) + "   ";
  fmt::format_to(std::back_inserter(os), "{}\"masks\": [\n {}", t_indent, t_indent);
  const auto& ms = t_dcs.masks();
  for (std::size_t i = 0; i < ms.size(); ++i)
  {
    const Mask& m = *ms[i];
    if (i > 0)
    {
      fmt::format_to(std::back_inserter(os), ",\n {}", t_indent);
    }
    fmt::format_to(std::back_inserter(os), R""({{ "id": {}, "type": "{}")"", i,
                   m.luminance ? "luminance" : "alpha");
    if (m.content)
    {
      fmt::format_to(std::back_inserter(os), ",\n");
      draw_calls(*m.content, inner.c_str());
    }
    fmt::format_to(std::back_inserter(os), " }}");
  }
  fmt::format_to(std::back_inserter(os), "\n{}],\n", t_indent);
}

// Compositing operators by their names in R (grDevices).
static const char* json_op(Group::Op t_op)
{
  static const char* const names[] = {
      "clear",      "source",     "over",       "in",         "out",
      "atop",       "dest",       "dest.over",  "dest.in",    "dest.out",
      "dest.atop",  "xor",        "add",        "saturate",   "multiply",
      "screen",     "overlay",    "darken",     "lighten",    "color.dodge",
      "color.burn", "hard.light", "soft.light", "difference", "exclusion"};
  const int i = static_cast<int>(t_op) - Group::CLEAR;
  return (i >= 0 && i < 25) ? names[i] : "over";
}

// Groups: their operator, destination (if any) and source, each like a page.
void RendererJSON::groups(const DrawStream& t_dcs, const char* t_indent)
{
  const std::string inner = std::string(t_indent) + "   ";
  const std::string content = inner + "   ";
  fmt::format_to(std::back_inserter(os), "{}\"groups\": [\n {}", t_indent, t_indent);
  const auto& gs = t_dcs.groups();
  for (std::size_t i = 0; i < gs.size(); ++i)
  {
    const Group& g = *gs[i];
    if (i > 0)
    {
      fmt::format_to(std::back_inserter(os), ",\n {}", t_indent);
    }
    fmt::format_to(std::back_inserter(os), R""({{ "id": {}, "op": "{}")"", i,
                   json_op(g.op));
    const auto page = [&](const char* t_name, const Page* t_page)
    {
      if (t_page == nullptr)
      {
        return;
      }
      fmt::format_to(std::back_inserter(os), ",\n {}\"{}\": {{\n", inner, t_name);
      draw_calls(*t_page, content.c_str());
      fmt::format_to(std::back_inserter(os), " }}");
    };
    page("destination", g.destination.get());
    page("source", g.source.get());
    fmt::format_to(std::back_inserter(os), " }}");
  }
  fmt::format_to(std::back_inserter(os), "\n{}],\n", t_indent);
}

// The fill, and the index of the pattern that overrides it.
void RendererJSON::fill(color_t t_fill, const Pattern* t_pattern)
{
  fmt::format_to(std::back_inserter(os), R""("fill": "{}", )"", hexcol(t_fill));
  const auto it =
      t_pattern != nullptr ? m_pattern_index.find(t_pattern) : m_pattern_index.end();
  if (it != m_pattern_index.end())
  {
    fmt::format_to(std::back_inserter(os), R""("pattern": {}, )"", it->second);
  }
}

void RendererJSON::visit(const Rect* t_rect)
{
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "rect", "clip_id": {}, "x": {:.2f}, "y": {:.2f}, "w": {:.2f}, "h": {:.2f}, )"",
      t_rect->clip_id, num(t_rect->rect.x), num(t_rect->rect.y), num(t_rect->rect.width),
      num(t_rect->rect.height));
  fill(t_rect->fill, t_rect->pattern);
  fmt::format_to(std::back_inserter(os), R""("line": {})"", json_lineinfo(t_rect->line));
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
      R""("type": "circle", "clip_id": {}, "x": {:.2f}, "y": {:.2f}, "r": {:.2f}, )"",
      t_circle->clip_id, num(t_circle->pos.x), num(t_circle->pos.y),
      num(t_circle->radius));
  fill(t_circle->fill, t_circle->pattern);
  fmt::format_to(std::back_inserter(os), R""("line": {})"",
                 json_lineinfo(t_circle->line));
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
  fmt::format_to(std::back_inserter(os), R""("type": "polygon", "clip_id": {}, )"",
                 t_polygon->clip_id);
  fill(t_polygon->fill, t_polygon->pattern);
  fmt::format_to(std::back_inserter(os), R""("line": {}, "points": )"",
                 json_lineinfo(t_polygon->line));
  json_verts(os, t_polygon->points);
}

void RendererJSON::visit(const Path* t_path)
{
  fmt::format_to(std::back_inserter(os), R""("type": "path", "clip_id": {}, )"",
                 t_path->clip_id);
  fill(t_path->fill, t_path->pattern);
  fmt::format_to(std::back_inserter(os), R""("rule": "{}", "line": {}, "nper": )"",
                 t_path->winding ? "winding" : "evenodd", json_lineinfo(t_path->line));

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

void RendererJSON::visit(const StrokeFill* t_stroke_fill)
{
  fmt::format_to(std::back_inserter(os), R""("type": "stroke_fill", "clip_id": {}, )"",
                 t_stroke_fill->clip_id);
  fill(t_stroke_fill->fill, t_stroke_fill->pattern);
  fmt::format_to(std::back_inserter(os), R""("line": {})"",
                 json_lineinfo(t_stroke_fill->line));
  outlines(*t_stroke_fill->path, " ");
}

void RendererJSON::visit(const GroupUse* t_use)
{
  const auto it = m_group_index.find(t_use->group);
  const auto& t = t_use->transform;
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "group", "clip_id": {}, "group": {}, "transform": [ {:.4f}, {:.4f}, {:.4f}, {:.4f}, {:.2f}, {:.2f} ])"",
      t_use->clip_id, it != m_group_index.end() ? static_cast<long>(it->second) : -1L,
      num(t.xx), num(t.yx), num(t.xy), num(t.yy), num(t.x0), num(t.y0));
}

// Glyph IDs of a font file at their positions (the outlines are not
// written).
void RendererJSON::visit(const Glyphs* t_glyphs)
{
  static const char* const styles[] = {"normal", "italic", "oblique"};
  const GlyphRun& run = *t_glyphs->run;
  const GlyphFace& face = *run.face;
  fmt::format_to(
      std::back_inserter(os),
      R""("type": "glyphs", "clip_id": {}, "col": "{}", "size": {:.2f}, "rot": {:.2f}, "font": {{ "file": )"",
      t_glyphs->clip_id, hexcol(t_glyphs->col), num(run.size), num(run.rot));
  json_string(os, face.file);
  fmt::format_to(std::back_inserter(os), R""(, "index": {}, "family": )"", face.index);
  json_string(os, face.family);
  fmt::format_to(std::back_inserter(os), R""(, "weight": {:.0f}, "style": "{}")"",
                 num(face.weight),
                 face.style >= 1 && face.style <= 3 ? styles[face.style - 1] : "normal");
  if (!face.variations.empty())
  {
    fmt::format_to(std::back_inserter(os), R""(, "variations": {{)"");
    for (std::size_t i = 0; i < face.variations.size(); ++i)
    {
      fmt::format_to(std::back_inserter(os), "{}", i > 0 ? ", " : " ");
      json_string(os, face.variations[i].axis);
      fmt::format_to(std::back_inserter(os), ": {}", num(face.variations[i].value));
    }
    fmt::format_to(std::back_inserter(os), " }}");
  }
  fmt::format_to(std::back_inserter(os), R""( }}, "glyphs": [)"");
  for (std::size_t i = 0; i < run.glyphs.size(); ++i)
  {
    const Glyph& g = run.glyphs[i];
    fmt::format_to(std::back_inserter(os),
                   R""({}{{ "id": {}, "x": {:.2f}, "y": {:.2f} }})"", i > 0 ? ", " : " ",
                   g.id, num(g.pos.x), num(g.pos.y));
  }
  fmt::format_to(std::back_inserter(os), " ]");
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
