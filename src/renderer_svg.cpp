#include "renderer_svg.h"

#include <cctype>
#include <cmath>
#include <functional>

#include <fmt/ostream.h>

#include "base_64.h"
#include "compress.h"
#include "uuid.h"

namespace unigd
{
namespace renderers
{

static inline void write_xml_escaped(fmt::memory_buffer& os, std::string_view text)
{
  for (const char& c : text)
  {
    switch (c)
    {
      case '&':
        fmt::format_to(std::back_inserter(os), "&amp;");
        break;
      case '<':
        fmt::format_to(std::back_inserter(os), "&lt;");
        break;
      case '>':
        fmt::format_to(std::back_inserter(os), "&gt;");
        break;
      case '"':
        fmt::format_to(std::back_inserter(os), "&quot;");
        break;
      case '\'':
        fmt::format_to(std::back_inserter(os), "&apos;");
        break;
      default:
        fmt::format_to(std::back_inserter(os), "{}", c);
    }
  }
}

// True if a family name can be written unquoted in CSS: space separated
// identifiers, none of them a generic family or CSS keyword.
static inline bool css_plain_family(std::string_view t_family)
{
  static const char* const keywords[] = {
      "serif", "sans-serif", "monospace", "cursive", "fantasy", "system-ui", "math",
      "emoji", "fangsong",   "inherit",   "initial", "unset",   "revert",    "default"};
  std::size_t start = 0;
  while (start <= t_family.size())
  {
    std::size_t end = t_family.find(' ', start);
    if (end == std::string_view::npos)
    {
      end = t_family.size();
    }
    const std::string word(t_family.substr(start, end - start));
    if (word.empty() ||
        !(std::isalpha(static_cast<unsigned char>(word[0])) || word[0] == '_'))
    {
      return false;
    }
    for (const char c : word)
    {
      if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'))
      {
        return false;
      }
    }
    std::string lower = word;
    for (char& c : lower)
    {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    for (const char* k : keywords)
    {
      if (lower == k)
      {
        return false;
      }
    }
    start = end + 1;
  }
  return true;
}

// CSS font-family list: the family the metrics came from, then the generic
// family as a fallback for viewers without that font.
static inline void write_font_family(fmt::memory_buffer& os, const TextInfo& t_text)
{
  std::string css;
  if (css_plain_family(t_text.font_family))
  {
    css = t_text.font_family;
  }
  else
  {
    css.push_back('\'');
    for (const char c : t_text.font_family)
    {
      if (c == '\'' || c == '\\')
      {
        css.push_back('\\');
      }
      css.push_back(c);
    }
    css.push_back('\'');
  }
  if (!t_text.font_generic.empty())
  {
    css += ", ";
    css += t_text.font_generic;
  }
  write_xml_escaped(os, css);
}

static inline void css_fill_or_none(fmt::memory_buffer& os, color_t col)
{
  int alpha = color::alpha(col);
  if (alpha == 0)
  {
    fmt::format_to(std::back_inserter(os), "fill: none;");
  }
  else
  {
    fmt::format_to(std::back_inserter(os), "fill: #{:02X}{:02X}{:02X};", color::red(col),
                   color::green(col), color::blue(col));
    if (alpha != 255)
    {
      fmt::format_to(std::back_inserter(os), "fill-opacity: {:.2f};", alpha / 255.0);
    }
  }
}

static inline void css_fill_or_omit(fmt::memory_buffer& os, color_t col)
{
  int alpha = color::alpha(col);
  if (alpha != 0)
  {
    fmt::format_to(std::back_inserter(os), "fill: #{:02X}{:02X}{:02X};", color::red(col),
                   color::green(col), color::blue(col));
    if (alpha != 255)
    {
      fmt::format_to(std::back_inserter(os), "fill-opacity: {:.2f};", alpha / 255.0);
    }
  }
}

static inline double scale_lty(int lty, double lwd)
{
  // Don't rescale if lwd < 1; 1 lwd = 1/96", document units are 1/72"
  // https://github.com/wch/r-source/blob/master/src/library/grDevices/src/cairo/cairoFns.c#L134
  return ((lwd > 1) ? lwd : 1) * (lty & 15) / 96.0 * 72;
}

static inline void css_lineinfo(fmt::memory_buffer& os, const LineInfo& line)
{
  // 1 lwd = 1/96", but units in rest of document are 1/72"
  fmt::format_to(std::back_inserter(os), "stroke-width: {:.2f};", line.lwd / 96.0 * 72);

  // Default is "stroke: #000000;" as declared in <style>
  if (line.col != color::rgba(0, 0, 0, 255))
  {
    int alpha = color::alpha(line.col);
    if (alpha == 0)
    {
      fmt::format_to(std::back_inserter(os), "stroke: none;");
    }
    else
    {
      fmt::format_to(std::back_inserter(os), "stroke: #{:02X}{:02X}{:02X};",
                     color::red(line.col), color::green(line.col), color::blue(line.col));
      if (alpha != color::byte_mask)
      {
        fmt::format_to(std::back_inserter(os), "stroke-opacity: {:.2f};",
                       color::byte_frac(alpha));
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
      // For details
      // https://github.com/wch/r-source/blob/trunk/src/include/R_ext/GraphicsEngine.h#L337
      fmt::format_to(std::back_inserter(os), " stroke-dasharray: ");
      // First number
      fmt::format_to(std::back_inserter(os), "{:.2f}", scale_lty(lty, line.lwd));
      lty = lty >> 4;
      // Remaining numbers
      for (int i = 1; i < 8 && lty & 15; i++)
      {
        fmt::format_to(std::back_inserter(os), ", {:.2f}", scale_lty(lty, line.lwd));
        lty = lty >> 4;
      }
      fmt::format_to(std::back_inserter(os), ";");
      break;
  }

  // Set line end shape
  switch (line.lend)
  {
    case LineInfo::GC_ROUND_CAP:  // declared to be default in <style>
      break;
    case LineInfo::GC_BUTT_CAP:
      fmt::format_to(std::back_inserter(os), "stroke-linecap: butt;");
      break;
    case LineInfo::GC_SQUARE_CAP:
      fmt::format_to(std::back_inserter(os), "stroke-linecap: square;");
      break;
    default:
      break;
  }

  // Set line join shape
  switch (line.ljoin)
  {
    case LineInfo::GC_ROUND_JOIN:  // declared to be default in <style>
      break;
    case LineInfo::GC_BEVEL_JOIN:
      fmt::format_to(std::back_inserter(os), "stroke-linejoin: bevel;");
      break;
    case LineInfo::GC_MITRE_JOIN:
      fmt::format_to(std::back_inserter(os), "stroke-linejoin: miter;");
      if (std::fabs(line.lmitre - 10.0) > 1e-3)
      {  // 10 is declared to be the default in <style>
        fmt::format_to(std::back_inserter(os), "stroke-miterlimit: {:.2f};", line.lmitre);
      }
      break;
    default:
      break;
  }
}

// Style of a shape, as written by the SVG renderers. Consecutive shapes with
// the same style are written as a group that carries the style once.
struct shape_style
{
  bool shape{false};  // can join a group
  LineInfo line{};
  bool has_fill{false};
  color_t fill{0};
  const Pattern* pattern{nullptr};
  int rule{-1};  // fill-rule: -1 not written, 0 evenodd, 1 nonzero
};

static inline bool same_style(const shape_style& a, const shape_style& b)
{
  return a.shape && b.shape && a.line.col == b.line.col && a.line.lwd == b.line.lwd &&
         a.line.lty == b.line.lty && a.line.lend == b.line.lend &&
         a.line.ljoin == b.line.ljoin && a.line.lmitre == b.line.lmitre &&
         a.has_fill == b.has_fill && a.fill == b.fill && a.pattern == b.pattern &&
         a.rule == b.rule;
}

class style_reader : public draw_call_visitor
{
 public:
  // t_portable: fill is an attribute that is always written (SVG's default is
  // black), and polylines carry fill="none".
  explicit style_reader(bool t_portable) : m_portable(t_portable) {}

  shape_style read(const DrawCall* t_dc)
  {
    m_style = shape_style();
    t_dc->visit(this);
    return m_style;
  }

  void visit(const Rect* t_rect) override
  {
    set(t_rect->line, true, t_rect->fill, t_rect->pattern, -1);
  }

  void visit(const Text*) override {}

  void visit(const Circle* t_circle) override
  {
    set(t_circle->line, true, t_circle->fill, t_circle->pattern, -1);
  }

  void visit(const Line* t_line) override { set(t_line->line, false, 0, nullptr, -1); }

  void visit(const Polyline* t_polyline) override
  {
    set(t_polyline->line, m_portable, 0, nullptr, -1);
  }

  void visit(const Polygon* t_polygon) override
  {
    set(t_polygon->line, true, t_polygon->fill, t_polygon->pattern, -1);
  }

  void visit(const Path* t_path) override
  {
    set(t_path->line, true, t_path->fill, t_path->pattern, t_path->winding ? 1 : 0);
  }

  void visit(const Raster*) override {}

  void visit(const StrokeFill* t_dc) override
  {
    set(t_dc->line, true, t_dc->fill, t_dc->pattern, t_dc->path->winding ? 1 : 0);
  }

  void visit(const GroupUse*) override {}

  void visit(const Glyphs*) override {}

 private:
  void set(const LineInfo& t_line, bool t_has_fill, color_t t_fill,
           const Pattern* t_pattern, int t_rule)
  {
    m_style.shape = true;
    m_style.line = t_line;
    // CSS styles omit a transparent fill
    m_style.has_fill =
        t_has_fill && (m_portable || t_pattern != nullptr || color::alpha(t_fill) != 0);
    m_style.fill = m_style.has_fill ? t_fill : 0;
    m_style.pattern = t_has_fill ? t_pattern : nullptr;
    m_style.rule = t_rule;
  }

  bool m_portable;
  shape_style m_style;
};

// Properties a style group can set, and the class that makes its shapes
// inherit each one (svg renderer).
struct group_prop
{
  const char* name;
  const char* cls;
};

static const group_prop group_props[] = {
    {"stroke-width", "iw"},      {"stroke", "is"},         {"stroke-opacity", "iso"},
    {"stroke-dasharray", "id"},  {"stroke-linecap", "ic"}, {"stroke-linejoin", "ij"},
    {"stroke-miterlimit", "im"}, {"fill", "if"},           {"fill-opacity", "ifo"},
    {"fill-rule", "ir"}};

// True if the CSS declarations t_css set property t_name.
static bool css_sets(const std::string& t_css, const char* t_name)
{
  const std::string key = std::string(t_name) + ":";
  for (std::size_t pos = t_css.find(key); pos != std::string::npos;
       pos = t_css.find(key, pos + 1))
  {
    if (pos == 0 || t_css[pos - 1] == ';' || t_css[pos - 1] == ' ')
    {
      return true;
    }
  }
  return false;
}

// Writes the draw calls of t_page in clip groups. Runs of two or more shapes
// with the same style become one group that carries the style, and the
// shapes are visited with *t_grouped set. A masked draw call is masked on
// its own (as in R's Cairo device), in a group that t_open_mask opens (false
// if it did not). t_clip_id(id) is the element ID of a clip. With t_blend,
// each draw call is blended on its own (as R's Cairo device composites each
// shape of a group's source), clipped in its own group: a clip group would
// isolate it from what it blends with.
template <typename ClipId, typename OpenGroup, typename OpenMask>
static void write_draw_calls(fmt::memory_buffer& os, const Page& t_page,
                             draw_call_visitor* t_renderer, bool* t_grouped,
                             bool t_portable, const char* t_blend, ClipId t_clip_id,
                             OpenGroup t_open_group, OpenMask t_open_mask)
{
  const auto open_clip = [&](clip_id_t t_id, bool t_first)
  {
    if (t_blend == nullptr)
    {
      fmt::format_to(std::back_inserter(os),
                     R""({}<g clip-path="url(#{})">)""
                     "\n",
                     t_first ? "" : "</g>", t_clip_id(t_id));
    }
  };
  style_reader reader(t_portable);
  clip_id_t last_id = t_page.cps.front().id;
  open_clip(last_id, true);
  // The draw call and the one after it, decoded into alternating views.
  DrawViews views[2];
  int cur = 0;
  DrawCursor cursor(t_page.dcs);
  const DrawCall* dc = cursor.next(views[cur]);
  while (dc != nullptr)
  {
    if (dc->clip_id != last_id)
    {
      open_clip(dc->clip_id, false);
      last_id = dc->clip_id;
    }
    const shape_style style = reader.read(dc);
    const DrawCall* next = cursor.next(views[1 - cur]);
    const auto joins = [&](const DrawCall* t_dc)
    {
      return t_dc != nullptr && t_dc->clip_id == last_id && t_dc->mask == nullptr &&
             same_style(reader.read(t_dc), style);
    };
    if (style.shape && dc->mask == nullptr && t_blend == nullptr && joins(next))
    {
      t_open_group(style);
      *t_grouped = true;
      dc->visit(t_renderer);
      os.push_back('\n');
      do
      {
        cur = 1 - cur;
        next->visit(t_renderer);
        os.push_back('\n');
        next = cursor.next(views[1 - cur]);
      } while (joins(next));
      *t_grouped = false;
      fmt::format_to(std::back_inserter(os), "</g>\n");
    }
    else
    {
      if (t_blend != nullptr)
      {
        fmt::format_to(std::back_inserter(os),
                       R""(<g style="mix-blend-mode: {};" clip-path="url(#{})">)"",
                       t_blend, t_clip_id(dc->clip_id));
      }
      const bool masked = dc->mask != nullptr && t_open_mask(dc->mask);
      dc->visit(t_renderer);
      if (masked)
      {
        fmt::format_to(std::back_inserter(os), "</g>");
      }
      if (t_blend != nullptr)
      {
        fmt::format_to(std::back_inserter(os), "</g>");
      }
      os.push_back('\n');
    }
    dc = next;
    cur = 1 - cur;
  }
  if (t_blend == nullptr)
  {
    fmt::format_to(std::back_inserter(os), "</g>\n");
  }
}

// Path data of the outlines of a clipping path, as R's Cairo device adds
// them to a path: circles (at least 0.5 in radius) clockwise from their right.
static void write_outline_data(fmt::memory_buffer& os, const ClipPath& t_path)
{
  for_each_outline(
      t_path,
      [&](gvertex<double> t_c, double t_r)
      {
        const double r = t_r > 0.5 ? t_r : 0.5;
        fmt::format_to(std::back_inserter(os),
                       "M{:.2f},{:.2f}A{:.2f},{:.2f} 0 1,1 {:.2f},{:.2f}"
                       "A{:.2f},{:.2f} 0 1,1 {:.2f},{:.2f}Z",
                       t_c.x + r, t_c.y, r, r, t_c.x - r, t_c.y, r, r, t_c.x + r, t_c.y);
      },
      [&](span<gvertex<double>> t_points, bool t_closed)
      {
        for (std::size_t i = 0; i < t_points.size(); ++i)
        {
          fmt::format_to(std::back_inserter(os), "{}{:.2f},{:.2f}", i == 0 ? 'M' : 'L',
                         t_points[i].x, t_points[i].y);
        }
        if (t_closed && !t_points.empty())
        {
          os.push_back('Z');
        }
      });
}

// Path data of the outlines of the glyphs of t_run; false if they have none.
static bool write_glyph_data(fmt::memory_buffer& os, const GlyphRun& t_run)
{
  bool any = false;
  for_each_glyph_contour(
      t_run,
      [&](gvertex<double> t_p)
      {
        fmt::format_to(std::back_inserter(os), "M{:.2f} {:.2f}", t_p.x, t_p.y);
        any = true;
      },
      [&](gvertex<double> t_p)
      { fmt::format_to(std::back_inserter(os), "L{:.2f} {:.2f}", t_p.x, t_p.y); },
      [&](gvertex<double>, gvertex<double> t_c, gvertex<double> t_p)
      {
        fmt::format_to(std::back_inserter(os), "Q{:.2f} {:.2f} {:.2f} {:.2f}", t_c.x,
                       t_c.y, t_p.x, t_p.y);
      },
      [&](gvertex<double> t_c1, gvertex<double> t_c2, gvertex<double> t_p)
      {
        fmt::format_to(std::back_inserter(os),
                       "C{:.2f} {:.2f} {:.2f} {:.2f} {:.2f} {:.2f}", t_c1.x, t_c1.y,
                       t_c2.x, t_c2.y, t_p.x, t_p.y);
      },
      [&]() { os.push_back('Z'); });
  return any;
}

static void write_clip_defs(fmt::memory_buffer& os, const std::vector<Clip>& t_cps,
                            const std::string& t_prefix, const std::string& t_suffix)
{
  for (const auto& cp : t_cps)
  {
    if (cp.path)
    {
      fmt::format_to(std::back_inserter(os), R""(<clipPath id="{}c{:d}{}"><path d=")"",
                     t_prefix, cp.id, t_suffix);
      write_outline_data(os, *cp.path);
      fmt::format_to(std::back_inserter(os),
                     R""(" clip-rule="{}"/></clipPath>)""
                     "\n",
                     cp.path->winding ? "nonzero" : "evenodd");
      continue;
    }
    fmt::format_to(
        std::back_inserter(os),
        R""(<clipPath id="{}c{:d}{}"><rect x="{:.2f}" y="{:.2f}" width="{:.2f}" height="{:.2f}"/></clipPath>)""
        "\n",
        t_prefix, cp.id, t_suffix, cp.rect.x, cp.rect.y, cp.rect.width, cp.rect.height);
  }
}

static void write_stop(fmt::memory_buffer& os, double t_offset, color_t t_col)
{
  fmt::format_to(std::back_inserter(os),
                 R""(<stop offset="{:.4f}" stop-color="#{:02X}{:02X}{:02X}")"", t_offset,
                 color::red(t_col), color::green(t_col), color::blue(t_col));
  if (!color::opaque(t_col))
  {
    fmt::format_to(std::back_inserter(os), R""( stop-opacity="{:.2f}")"",
                   color::alpha_frac(t_col));
  }
  fmt::format_to(std::back_inserter(os), "/>\n");
}

static color_t mix(color_t t_a, color_t t_b, double t_w)
{
  const auto c = [&](color_t a, color_t b)
  {
    return static_cast<color_t>(std::lround(a + (static_cast<double>(b) - a) * t_w));
  };
  return color::rgba(
      c(color::red(t_a), color::red(t_b)), c(color::green(t_a), color::green(t_b)),
      c(color::blue(t_a), color::blue(t_b)), c(color::alpha(t_a), color::alpha(t_b)));
}

// Gradient stops with Cairo's extend semantics: "none" is transparent
// outside the stops, and "repeat" wraps from the last stop to the first.
static void write_stops(fmt::memory_buffer& os, const Pattern& t_pattern)
{
  const auto& stops = t_pattern.stops;
  if (stops.empty())
  {
    return;
  }
  const double first = stops.front().offset;
  const double last = stops.back().offset;
  const color_t clear = color::rgba(255, 255, 255, 0);
  color_t wrap = 0;
  const bool repeat = t_pattern.extend == Pattern::REPEAT && first + 1 - last > 0 &&
                      (first > 0 || last < 1);
  if (repeat)
  {
    wrap = mix(stops.back().col, stops.front().col, (1 - last) / (first + 1 - last));
    write_stop(os, 0, wrap);
  }
  if (t_pattern.extend == Pattern::NONE)
  {
    write_stop(os, first, clear);
  }
  for (const auto& stop : stops)
  {
    write_stop(os, stop.offset, stop.col);
  }
  if (t_pattern.extend == Pattern::NONE)
  {
    write_stop(os, last, clear);
  }
  if (repeat)
  {
    write_stop(os, 1, wrap);
  }
}

using pattern_ids = std::unordered_map<const Pattern*, std::size_t>;
using mask_ids = std::unordered_map<const Mask*, std::size_t>;
using group_ids = std::unordered_map<const Group*, std::size_t>;

// The mix-blend-mode of a compositing operator, null if CSS has none.
static const char* blend_mode(Group::Op t_op)
{
  switch (t_op)
  {
    case Group::MULTIPLY:
      return "multiply";
    case Group::SCREEN:
      return "screen";
    case Group::OVERLAY:
      return "overlay";
    case Group::DARKEN:
      return "darken";
    case Group::LIGHTEN:
      return "lighten";
    case Group::COLOR_DODGE:
      return "color-dodge";
    case Group::COLOR_BURN:
      return "color-burn";
    case Group::HARD_LIGHT:
      return "hard-light";
    case Group::SOFT_LIGHT:
      return "soft-light";
    case Group::DIFFERENCE:
      return "difference";
    case Group::EXCLUSION:
      return "exclusion";
    case Group::ADD:
      return "plus-lighter";
    default:
      return nullptr;
  }
}

// True if t_dcs, or a tile, mask or group it uses, uses a group.
static bool uses_groups(const DrawStream& t_dcs)
{
  if (!t_dcs.groups().empty())
  {
    return true;
  }
  for (const auto& p : t_dcs.patterns())
  {
    if (p->content && uses_groups(p->content->dcs))
    {
      return true;
    }
  }
  for (const auto& m : t_dcs.masks())
  {
    if (m->content && uses_groups(m->content->dcs))
    {
      return true;
    }
  }
  return false;
}

// Definitions of the patterns, masks and groups of t_dcs, and of those their
// tiles, masks and groups use, numbered in t_ids, t_mask_ids and
// t_group_ids. t_draw(page, clip_prefix, blend) writes the draw calls of a
// tile, mask or group. Extends SVG lacks: "reflect" tiles are mirrored in a
// tile of twice the size, and "none" and "pad" tiles (SVG can not extend
// edge pixels) are drawn once. A group is a <g> (with t_group_attrs) that
// <use> elements draw: its operator is a mix-blend-mode of each source draw
// call in an isolated group, and operators CSS lacks fall back to "over"
// (see fallback_layers()).
template <typename Draw>
static void write_defs(fmt::memory_buffer& os, const DrawStream& t_dcs,
                       pattern_ids* t_ids, mask_ids* t_mask_ids, group_ids* t_group_ids,
                       const std::string& t_suffix, const char* t_group_attrs,
                       Draw t_draw)
{
  for (const auto& ptr : t_dcs.patterns())
  {
    const Pattern& p = *ptr;
    if (t_ids->count(&p) != 0)
    {
      continue;
    }
    if (p.type == Pattern::TILING && p.content)
    {
      write_defs(os, p.content->dcs, t_ids, t_mask_ids, t_group_ids, t_suffix,
                 t_group_attrs, t_draw);
    }
    const std::size_t n = t_ids->size();
    t_ids->emplace(&p, n);
    if (p.type == Pattern::TILING)
    {
      const auto& t = p.tile;
      const std::string prefix = fmt::format("p{}", n);
      if (!p.content)
      {
        continue;
      }
      write_clip_defs(os, p.content->cps, prefix, t_suffix);
      const double pw = p.content->size.x;
      const double ph = p.content->size.y;
      switch (p.extend)
      {
        case Pattern::REPEAT:
          fmt::format_to(
              std::back_inserter(os),
              R""(<pattern id="{}{}" patternUnits="userSpaceOnUse" x="{:.4f}" y="{:.4f}" width="{:.4f}" height="{:.4f}">)""
              "\n"
              R""(<g transform="translate({:.4f},{:.4f})">)""
              "\n",
              prefix, t_suffix, t.x, t.y, t.width, t.height, -t.x, -t.y);
          t_draw(*p.content, prefix, nullptr);
          fmt::format_to(std::back_inserter(os), "</g>\n");
          break;
        case Pattern::REFLECT:
        {
          // The tile and its mirror images, each clipped to the tile. Written
          // out rather than <use>d, as the stylesheet does not reach into
          // <use> copies.
          fmt::format_to(
              std::back_inserter(os),
              R""(<clipPath id="{}k{}"><rect width="{:.4f}" height="{:.4f}"/></clipPath>)""
              "\n"
              R""(<pattern id="{}{}" patternUnits="userSpaceOnUse" x="{:.4f}" y="{:.4f}" width="{:.4f}" height="{:.4f}">)""
              "\n",
              prefix, t_suffix, t.width, t.height, prefix, t_suffix, t.x, t.y,
              2 * t.width, 2 * t.height);
          const int mirrors[4][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
          for (const auto& m : mirrors)
          {
            fmt::format_to(
                std::back_inserter(os),
                R""(<g transform="matrix({},0,0,{},{:.4f},{:.4f})" clip-path="url(#{}k{})">)""
                R""(<g transform="translate({:.4f},{:.4f})">)""
                "\n",
                m[0], m[1], m[0] < 0 ? 2 * t.width : 0.0, m[1] < 0 ? 2 * t.height : 0.0,
                prefix, t_suffix, -t.x, -t.y);
            t_draw(*p.content, prefix, nullptr);
            fmt::format_to(std::back_inserter(os), "</g></g>\n");
          }
          break;
        }
        default:
          fmt::format_to(
              std::back_inserter(os),
              R""(<clipPath id="{}k{}"><rect x="{:.4f}" y="{:.4f}" width="{:.4f}" height="{:.4f}"/></clipPath>)""
              "\n",
              prefix, t_suffix, t.x, t.y, t.width, t.height);
          fmt::format_to(
              std::back_inserter(os),
              R""(<pattern id="{}{}" patternUnits="userSpaceOnUse" x="0" y="0" width="{:.4f}" height="{:.4f}">)""
              "\n"
              R""(<g clip-path="url(#{}k{})">)""
              "\n",
              prefix, t_suffix, pw, ph, prefix, t_suffix);
          t_draw(*p.content, prefix, nullptr);
          fmt::format_to(std::back_inserter(os), "</g>\n");
          break;
      }
      fmt::format_to(std::back_inserter(os), "</pattern>\n");
      continue;
    }
    const char* spread = p.extend == Pattern::REPEAT    ? R""( spreadMethod="repeat")""
                         : p.extend == Pattern::REFLECT ? R""( spreadMethod="reflect")""
                                                        : "";
    if (p.type == Pattern::LINEAR_GRADIENT)
    {
      fmt::format_to(
          std::back_inserter(os),
          R""(<linearGradient id="p{}{}" gradientUnits="userSpaceOnUse" x1="{:.2f}" y1="{:.2f}" x2="{:.2f}" y2="{:.2f}"{}>)""
          "\n",
          n, t_suffix, p.p1.x, p.p1.y, p.p2.x, p.p2.y, spread);
    }
    else
    {
      fmt::format_to(
          std::back_inserter(os),
          R""(<radialGradient id="p{}{}" gradientUnits="userSpaceOnUse" fx="{:.2f}" fy="{:.2f}" fr="{:.2f}" cx="{:.2f}" cy="{:.2f}" r="{:.2f}"{}>)""
          "\n",
          n, t_suffix, p.p1.x, p.p1.y, p.r1, p.p2.x, p.p2.y, p.r2, spread);
    }
    write_stops(os, p);
    fmt::format_to(
        std::back_inserter(os), "{}\n",
        p.type == Pattern::LINEAR_GRADIENT ? "</linearGradient>" : "</radialGradient>");
  }
  // A mask covers the page (the default mask region would cut off strokes
  // and empty boxes), in the user space of what it masks.
  for (const auto& ptr : t_dcs.masks())
  {
    const Mask& m = *ptr;
    if (t_mask_ids->count(&m) != 0 || !m.content)
    {
      continue;
    }
    write_defs(os, m.content->dcs, t_ids, t_mask_ids, t_group_ids, t_suffix,
               t_group_attrs, t_draw);
    const std::size_t n = t_mask_ids->size();
    t_mask_ids->emplace(&m, n);
    const std::string prefix = fmt::format("m{}", n);
    write_clip_defs(os, m.content->cps, prefix, t_suffix);
    fmt::format_to(
        std::back_inserter(os),
        R""(<mask id="{}{}" maskUnits="userSpaceOnUse" x="0" y="0" width="{:.2f}" height="{:.2f}" mask-type="{}">)""
        "\n",
        prefix, t_suffix, m.content->size.x, m.content->size.y,
        m.luminance ? "luminance" : "alpha");
    t_draw(*m.content, prefix, nullptr);
    fmt::format_to(std::back_inserter(os), "</mask>\n");
  }
  for (const auto& ptr : t_dcs.groups())
  {
    const Group& g = *ptr;
    if (t_group_ids->count(&g) != 0)
    {
      continue;
    }
    const char* blend = blend_mode(g.op);
    const Page* dst = g.destination.get();
    const Page* src = g.source.get();
    if (blend == nullptr)
    {
      fallback_layers(g, &dst, &src);
    }
    for (const Page* p : {dst, src})
    {
      if (p != nullptr)
      {
        write_defs(os, p->dcs, t_ids, t_mask_ids, t_group_ids, t_suffix, t_group_attrs,
                   t_draw);
      }
    }
    const std::size_t n = t_group_ids->size();
    t_group_ids->emplace(&g, n);
    const std::string dst_prefix = fmt::format("g{}d", n);
    const std::string src_prefix = fmt::format("g{}s", n);
    if (dst != nullptr)
    {
      write_clip_defs(os, dst->cps, dst_prefix, t_suffix);
    }
    if (src != nullptr)
    {
      write_clip_defs(os, src->cps, src_prefix, t_suffix);
    }
    fmt::format_to(std::back_inserter(os),
                   R""(<g id="g{}{}"{}{}>)""
                   "\n",
                   n, t_suffix, t_group_attrs,
                   blend != nullptr ? R""( style="isolation: isolate;")"" : "");
    if (dst != nullptr)
    {
      t_draw(*dst, dst_prefix, nullptr);
    }
    if (src != nullptr)
    {
      t_draw(*src, src_prefix, blend);
    }
    fmt::format_to(std::back_inserter(os), "</g>\n");
  }
}

RendererSVG::RendererSVG(extra_css_ptr t_extra_css)
    : os(), m_extra_css(std::move(t_extra_css))
{
}

void RendererSVG::render(const Page& t_page, double t_scale)
{
  m_scale = t_scale;
  m_pattern_ids.clear();
  m_mask_ids.clear();
  m_group_ids.clear();
  this->page(t_page);
}

void RendererSVG::fill(fmt::memory_buffer& t_os, color_t t_fill,
                       const Pattern* t_pattern) const
{
  const auto it =
      t_pattern != nullptr ? m_pattern_ids.find(t_pattern) : m_pattern_ids.end();
  if (it != m_pattern_ids.end())
  {
    fmt::format_to(std::back_inserter(t_os), "fill: url(#p{});", it->second);
    return;
  }
  css_fill_or_omit(t_os, t_fill);
}

void RendererSVG::draw_calls(const Page& t_page, const std::string& t_clip_prefix,
                             const char* t_blend)
{
  write_draw_calls(
      os, t_page, this, &m_grouped, false, t_blend,
      [&](clip_id_t t_id) { return fmt::format("{}c{:d}", t_clip_prefix, t_id); },
      [&](const shape_style& t_style)
      {
        fmt::memory_buffer style;
        css_lineinfo(style, t_style.line);
        if (t_style.has_fill)
        {
          fill(style, t_style.fill, t_style.pattern);
        }
        if (t_style.rule >= 0)
        {
          fmt::format_to(std::back_inserter(style), "fill-rule: {};",
                         t_style.rule == 1 ? "nonzero" : "evenodd");
        }
        const std::string css(style.data(), style.size());
        fmt::format_to(std::back_inserter(os), "<g class=\"");
        bool first = true;
        for (const auto& prop : group_props)
        {
          if (css_sets(css, prop.name))
          {
            fmt::format_to(std::back_inserter(os), "{}{}", first ? "" : " ", prop.cls);
            first = false;
          }
        }
        fmt::format_to(std::back_inserter(os), "\" style=\"{}\">\n", css);
      },
      [&](const Mask* t_mask)
      {
        const auto it = m_mask_ids.find(t_mask);
        if (it == m_mask_ids.end())
        {
          return false;
        }
        fmt::format_to(std::back_inserter(os), R""(<g mask="url(#m{})">)"", it->second);
        return true;
      });
}

void RendererSVG::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(os.begin());
  *t_size = os.size();
}

void RendererSVG::page(const Page& t_page)
{
  os.reserve((t_page.dcs.size() + t_page.cps.size()) * 128 + 512);
  fmt::format_to(
      std::back_inserter(os),
      R""(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" class="httpgd" )"");
  fmt::format_to(std::back_inserter(os),
                 R""(width="{:.2f}" height="{:.2f}" viewBox="0 0 {:.2f} {:.2f}")"",
                 t_page.size.x * m_scale, t_page.size.y * m_scale, t_page.size.x,
                 t_page.size.y);
  fmt::format_to(std::back_inserter(os),
                 ">\n<defs>\n"
                 "  <style type='text/css'><![CDATA[\n");
  // First, as @import rules must precede all other rules
  if (m_extra_css)
  {
    const std::string& css = *m_extra_css;
    // "]]>" would end the CDATA section early
    std::size_t pos = 0;
    for (std::size_t end; (end = css.find("]]>", pos)) != std::string::npos;
         pos = end + 3)
    {
      fmt::format_to(std::back_inserter(os), "{}]]]]><![CDATA[>",
                     css.substr(pos, end - pos));
    }
    fmt::format_to(std::back_inserter(os), "{}\n", css.substr(pos));
  }
  fmt::format_to(std::back_inserter(os),
                 "    .httpgd line, .httpgd polyline, .httpgd polygon, .httpgd path, "
                 ".httpgd rect, .httpgd circle {{\n"
                 "      fill: none;\n"
                 "      stroke: #000000;\n"
                 "      stroke-linecap: round;\n"
                 "      stroke-linejoin: round;\n"
                 "      stroke-miterlimit: 10.00;\n"
                 "    }}\n"
                 "    .httpgd text {{\n"
                 "      white-space: pre;\n"
                 "    }}\n");
  // Shapes in a style group inherit the properties the group sets, with a
  // specificity above the rules for element types.
  for (const auto& prop : group_props)
  {
    fmt::format_to(std::back_inserter(os), "    .httpgd .{} > * {{ {}: inherit; }}\n",
                   prop.cls, prop.name);
  }
  // The same for group content: the copies <use> draws are not descendants
  // of the svg element (shadow trees).
  if (uses_groups(t_page.dcs))
  {
    fmt::format_to(std::back_inserter(os),
                   "    .ug line, .ug polyline, .ug polygon, .ug path, .ug rect, "
                   ".ug circle {{\n"
                   "      fill: none;\n"
                   "      stroke: #000000;\n"
                   "      stroke-linecap: round;\n"
                   "      stroke-linejoin: round;\n"
                   "      stroke-miterlimit: 10.00;\n"
                   "    }}\n"
                   "    .ug text {{\n"
                   "      white-space: pre;\n"
                   "    }}\n");
    for (const auto& prop : group_props)
    {
      fmt::format_to(std::back_inserter(os), "    .ug .{} > * {{ {}: inherit; }}\n",
                     prop.cls, prop.name);
    }
  }
  fmt::format_to(std::back_inserter(os), "  ]]></style>\n");

  write_clip_defs(os, t_page.cps, "", "");
  write_defs(os, t_page.dcs, &m_pattern_ids, &m_mask_ids, &m_group_ids, "",
             R""( class="ug")"",
             [&](const Page& t_tile, const std::string& t_prefix, const char* t_blend)
             { draw_calls(t_tile, t_prefix, t_blend); });
  fmt::format_to(std::back_inserter(os),
                 "</defs>\n"
                 R""(<rect width="{:.2f}" height="{:.2f}" style="stroke: none;)"",
                 t_page.size.x, t_page.size.y);

  css_fill_or_none(os, t_page.fill);

  fmt::format_to(std::back_inserter(os), R""("/>)""
                                         "\n");

  draw_calls(t_page, "", nullptr);
  fmt::format_to(std::back_inserter(os), "</svg>");
}

void RendererSVG::visit(const Text* t_text)
{
  // If we specify the clip path inside <image>, the "transform" also
  // affects the clip path, so we need to specify clip path at an outer level
  // (according to svglite)
  // Keep leading/trailing/repeated spaces, textLength assumes them. xml:space for
  // viewers that ignore the stylesheet's white-space rule
  fmt::format_to(std::back_inserter(os), R""(<g><text xml:space="preserve" )"");

  if (t_text->rot == 0.0)
  {
    fmt::format_to(std::back_inserter(os), R""(x="{:.2f}" y="{:.2f}" )"", t_text->pos.x,
                   t_text->pos.y);
  }
  else
  {
    fmt::format_to(std::back_inserter(os),
                   R""(transform="translate({:.2f},{:.2f}) rotate({:.2f})" )"",
                   t_text->pos.x, t_text->pos.y, t_text->rot * -1.0);
  }

  if (t_text->hadj == 0.5)
  {
    fmt::format_to(std::back_inserter(os), R""(text-anchor="middle" )"");
  }
  else if (t_text->hadj == 1)
  {
    fmt::format_to(std::back_inserter(os), R""(text-anchor="end" )"");
  }

  fmt::format_to(std::back_inserter(os), "style=\"");
  fmt::format_to(std::back_inserter(os), "font-family: ");
  write_font_family(os, t_text->text);
  fmt::format_to(std::back_inserter(os), ";font-size: {:.2f}px;", t_text->text.fontsize);

  if (t_text->text.weight != 400)
  {
    if (t_text->text.weight == 700)
    {
      fmt::format_to(std::back_inserter(os), "font-weight: bold;");
    }
    else
    {
      fmt::format_to(std::back_inserter(os), "font-weight: {};", t_text->text.weight);
    }
  }
  if (t_text->text.italic)
  {
    fmt::format_to(std::back_inserter(os), "font-style: italic;");
  }
  if (t_text->col != (int)color::rgb(0, 0, 0))
  {
    css_fill_or_none(os, t_text->col);
  }
  if (t_text->text.features.length() > 0)
  {
    fmt::format_to(std::back_inserter(os), "font-feature-settings: ");
    write_xml_escaped(os, t_text->text.features);
    fmt::format_to(std::back_inserter(os), ";");
  }
  fmt::format_to(std::back_inserter(os), "\"");
  if (t_text->text.txtwidth_px > 0)
  {
    fmt::format_to(std::back_inserter(os),
                   R""( textLength="{:.2f}px" lengthAdjust="spacingAndGlyphs")"",
                   t_text->text.txtwidth_px);
  }
  fmt::format_to(std::back_inserter(os), ">");
  write_xml_escaped(os, t_text->str);
  fmt::format_to(std::back_inserter(os), "</text></g>");
}

void RendererSVG::visit(const Circle* t_circle)
{
  fmt::format_to(std::back_inserter(os),
                 R""(<circle cx="{:.2f}" cy="{:.2f}" r="{:.2f}")"", t_circle->pos.x,
                 t_circle->pos.y, t_circle->radius);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "/>");
    return;
  }

  fmt::format_to(std::back_inserter(os), " style=\"");
  css_lineinfo(os, t_circle->line);
  fill(os, t_circle->fill, t_circle->pattern);
  fmt::format_to(std::back_inserter(os), "\"/>");
}

void RendererSVG::visit(const Line* t_line)
{
  fmt::format_to(std::back_inserter(os),
                 R""(<line x1="{:.2f}" y1="{:.2f}" x2="{:.2f}" y2="{:.2f}")"",
                 t_line->orig.x, t_line->orig.y, t_line->dest.x, t_line->dest.y);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "/>");
    return;
  }

  fmt::format_to(std::back_inserter(os), " style=\"");
  css_lineinfo(os, t_line->line);
  fmt::format_to(std::back_inserter(os), "\"/>");
}

void RendererSVG::visit(const Rect* t_rect)
{
  fmt::format_to(std::back_inserter(os),
                 R""(<rect x="{:.2f}" y="{:.2f}" width="{:.2f}" height="{:.2f}")"",
                 t_rect->rect.x, t_rect->rect.y, t_rect->rect.width, t_rect->rect.height);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "/>");
    return;
  }

  fmt::format_to(std::back_inserter(os), " style=\"");
  css_lineinfo(os, t_rect->line);
  fill(os, t_rect->fill, t_rect->pattern);
  fmt::format_to(std::back_inserter(os), "\"/>");
}

void RendererSVG::visit(const Polyline* t_polyline)
{
  fmt::format_to(std::back_inserter(os), "<polyline points=\"");
  for (auto it = t_polyline->points.begin(); it != t_polyline->points.end(); ++it)
  {
    if (it != t_polyline->points.begin())
    {
      fmt::format_to(std::back_inserter(os), " ");
    }
    fmt::format_to(std::back_inserter(os), "{:.2f},{:.2f}", it->x, it->y);
  }
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" style=\"");
  css_lineinfo(os, t_polyline->line);
  fmt::format_to(std::back_inserter(os), "\"/>");
}

void RendererSVG::visit(const Polygon* t_polygon)
{
  fmt::format_to(std::back_inserter(os), "<polygon points=\"");
  for (auto it = t_polygon->points.begin(); it != t_polygon->points.end(); ++it)
  {
    if (it != t_polygon->points.begin())
    {
      fmt::format_to(std::back_inserter(os), " ");
    }
    fmt::format_to(std::back_inserter(os), "{:.2f},{:.2f}", it->x, it->y);
  }
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" ");

  fmt::format_to(std::back_inserter(os), "style=\"");
  css_lineinfo(os, t_polygon->line);
  fill(os, t_polygon->fill, t_polygon->pattern);
  fmt::format_to(std::back_inserter(os), "\" ");

  fmt::format_to(std::back_inserter(os), "/>");
}

void RendererSVG::visit(const Path* t_path)
{
  fmt::format_to(std::back_inserter(os), "<path d=\"");

  auto it_poly = t_path->nper.begin();
  std::size_t left = 0;
  for (auto it = t_path->points.begin(); it != t_path->points.end(); ++it)
  {
    if (left == 0)
    {
      left = (*it_poly) - 1;
      ++it_poly;
      fmt::format_to(std::back_inserter(os), "M{:.2f} {:.2f}", it->x, it->y);
    }
    else
    {
      --left;
      fmt::format_to(std::back_inserter(os), "L{:.2f} {:.2f}", it->x, it->y);

      if (left == 0)
      {
        fmt::format_to(std::back_inserter(os), "Z");
      }
    }
  }

  // Finish path data
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" style=\"");
  css_lineinfo(os, t_path->line);
  fill(os, t_path->fill, t_path->pattern);
  fmt::format_to(std::back_inserter(os), "fill-rule: ");
  fmt::format_to(std::back_inserter(os), "{}", t_path->winding ? "nonzero" : "evenodd");
  fmt::format_to(std::back_inserter(os), ";\"/>");
}

void RendererSVG::visit(const StrokeFill* t_stroke_fill)
{
  fmt::format_to(std::back_inserter(os), "<path d=\"");
  write_outline_data(os, *t_stroke_fill->path);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" style=\"");
  css_lineinfo(os, t_stroke_fill->line);
  fill(os, t_stroke_fill->fill, t_stroke_fill->pattern);
  fmt::format_to(std::back_inserter(os), "fill-rule: {};\"/>",
                 t_stroke_fill->path->winding ? "nonzero" : "evenodd");
}

// SVG and Cairo matrices have the same order.
static void write_use(fmt::memory_buffer& os, std::size_t t_id,
                      const std::string& t_suffix, const Transform& t)
{
  fmt::format_to(std::back_inserter(os), R""(<use xlink:href="#g{}{}")"", t_id, t_suffix);
  const auto zero = [](double t_v)
  {
    return std::fabs(t_v) < 1e-9;
  };
  if (!zero(t.xx - 1) || !zero(t.yx) || !zero(t.xy) || !zero(t.yy - 1) || !zero(t.x0) ||
      !zero(t.y0))
  {
    fmt::format_to(std::back_inserter(os),
                   R""( transform="matrix({:.4f},{:.4f},{:.4f},{:.4f},{:.2f},{:.2f})")"",
                   t.xx, t.yx, t.xy, t.yy, t.x0, t.y0);
  }
  fmt::format_to(std::back_inserter(os), "/>");
}

void RendererSVG::visit(const GroupUse* t_use)
{
  const auto it = m_group_ids.find(t_use->group);
  if (it != m_group_ids.end())
  {
    write_use(os, it->second, "", t_use->transform);
  }
}

// Glyph outlines as one path (in any viewer, without the font), bitmap
// glyphs as images.
void RendererSVG::visit(const Glyphs* t_glyphs)
{
  if (color::transparent(t_glyphs->col))
  {
    return;
  }
  fmt::memory_buffer d;
  if (write_glyph_data(d, *t_glyphs->run))
  {
    fmt::format_to(std::back_inserter(os), R""(<path d="{}" style="stroke: none;)"",
                   std::string_view(d.data(), d.size()));
    css_fill_or_none(os, t_glyphs->col);
    fmt::format_to(std::back_inserter(os), R""("/>)"");
  }
  for_each_glyph_image(*t_glyphs, [&](const Raster& t_raster) { visit(&t_raster); });
}

void RendererSVG::visit(const Raster* t_raster)
{
  // If we specify the clip path inside <image>, the "transform" also
  // affects the clip path, so we need to specify clip path at an outer level
  // (according to svglite)
  fmt::format_to(std::back_inserter(os), "<g><image ");
  fmt::format_to(std::back_inserter(os),
                 R""( x="{:.2f}" y="{:.2f}" width="{:.2f}" height="{:.2f}" )"",
                 t_raster->rect.x, t_raster->rect.y, t_raster->rect.width,
                 t_raster->rect.height);
  fmt::format_to(std::back_inserter(os), R""(preserveAspectRatio="none" )"");
  if (!t_raster->interpolate)
  {
    fmt::format_to(std::back_inserter(os), R""(image-rendering="pixelated" )"");
  }
  if (t_raster->rot != 0)
  {
    fmt::format_to(std::back_inserter(os),
                   R""(transform="rotate({:.2f},{:.2f},{:.2f})" )"", -1.0 * t_raster->rot,
                   t_raster->rect.x, t_raster->rect.y + t_raster->rect.height);
  }
  fmt::format_to(std::back_inserter(os), " xlink:href=\"data:image/png;base64,");
  fmt::format_to(std::back_inserter(os), "{}", raster_base64(*t_raster));
  fmt::format_to(std::back_inserter(os), "\"/></g>");
}

// Portable SVG renderer

static inline void att_fill_or_none(fmt::memory_buffer& os, color_t col)
{
  int alpha = color::alpha(col);
  if (alpha == 0)
  {
    fmt::format_to(std::back_inserter(os), R""( fill="none")"");
  }
  else
  {
    fmt::format_to(std::back_inserter(os), R""( fill="#{:02X}{:02X}{:02X}")"",
                   color::red(col), color::green(col), color::blue(col));
    if (alpha != color::byte_mask)
    {
      fmt::format_to(std::back_inserter(os), R""( fill-opacity="{:.2f}")"",
                     color::byte_frac(alpha));
    }
  }
}

static inline void att_lineinfo(fmt::memory_buffer& os, const LineInfo& line)
{
  // 1 lwd = 1/96", but units in rest of document are 1/72"
  fmt::format_to(std::back_inserter(os), R""(stroke-width="{:.2f}")"",
                 line.lwd / 96.0 * 72);

  // Default is "stroke: none;"
  color_t alpha = color::alpha(line.col);
  if (alpha != 0)
  {
    fmt::format_to(std::back_inserter(os), R""( stroke="#{:02X}{:02X}{:02X}")"",
                   color::red(line.col), color::green(line.col), color::blue(line.col));
    if (alpha != color::byte_mask)
    {
      fmt::format_to(std::back_inserter(os), R""( stroke-opacity="{:.2f}")"",
                     color::byte_frac(alpha));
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
      // For details
      // https://github.com/wch/r-source/blob/trunk/src/include/R_ext/GraphicsEngine.h#L337
      fmt::format_to(std::back_inserter(os), R""( stroke-dasharray="{:.2f})"",
                     scale_lty(lty, line.lwd));
      lty = lty >> 4;
      // Remaining numbers
      for (int i = 1; i < 8 && lty & 15; i++)
      {
        fmt::format_to(std::back_inserter(os), ", {:.2f}", scale_lty(lty, line.lwd));
        lty = lty >> 4;
      }
      fmt::format_to(std::back_inserter(os), "\"");
      break;
  }

  // Set line end shape
  switch (line.lend)
  {
    case LineInfo::GC_ROUND_CAP:
      fmt::format_to(std::back_inserter(os), R""( stroke-linecap="round")"");
      break;
    case LineInfo::GC_BUTT_CAP:
      // SVG default
      break;
    case LineInfo::GC_SQUARE_CAP:
      fmt::format_to(std::back_inserter(os), R""( stroke-linecap="square")"");
      break;
    default:
      break;
  }

  // Set line join shape
  switch (line.ljoin)
  {
    case LineInfo::GC_ROUND_JOIN:
      fmt::format_to(std::back_inserter(os), R""( stroke-linejoin="round")"");
      break;
    case LineInfo::GC_BEVEL_JOIN:
      fmt::format_to(std::back_inserter(os), R""( stroke-linejoin="bevel")"");
      break;
    case LineInfo::GC_MITRE_JOIN:
      // default
      if (std::fabs(line.lmitre - 4.0) > 1e-3)
      {  // 4 is the SVG default
        fmt::format_to(std::back_inserter(os), R""( stroke-miterlimit="{:.2f}")"",
                       line.lmitre);
      }
      break;
    default:
      break;
  }
}

RendererSVGPortable::RendererSVGPortable() : os() {}

void RendererSVGPortable::render(const Page& t_page, double t_scale)
{
  m_unique_id = unigd::uuid::uuid();
  m_scale = t_scale;
  m_pattern_ids.clear();
  m_mask_ids.clear();
  m_group_ids.clear();
  this->page(t_page);
}

void RendererSVGPortable::fill(fmt::memory_buffer& t_os, color_t t_fill,
                               const Pattern* t_pattern) const
{
  const auto it =
      t_pattern != nullptr ? m_pattern_ids.find(t_pattern) : m_pattern_ids.end();
  if (it != m_pattern_ids.end())
  {
    fmt::format_to(std::back_inserter(t_os), R""( fill="url(#p{}-{})")"", it->second,
                   m_unique_id);
    return;
  }
  att_fill_or_none(t_os, t_fill);
}

void RendererSVGPortable::draw_calls(const Page& t_page, const std::string& t_clip_prefix,
                                     const char* t_blend)
{
  write_draw_calls(
      os, t_page, this, &m_grouped, true, t_blend, [&](clip_id_t t_id)
      { return fmt::format("{}c{:d}-{}", t_clip_prefix, t_id, m_unique_id); },
      [&](const shape_style& t_style)
      {
        fmt::format_to(std::back_inserter(os), "<g ");
        att_lineinfo(os, t_style.line);
        if (t_style.has_fill)
        {
          fill(os, t_style.fill, t_style.pattern);
        }
        if (t_style.rule >= 0)
        {
          fmt::format_to(std::back_inserter(os), R""( fill-rule="{}")"",
                         t_style.rule == 1 ? "nonzero" : "evenodd");
        }
        fmt::format_to(std::back_inserter(os), ">\n");
      },
      [&](const Mask* t_mask)
      {
        const auto it = m_mask_ids.find(t_mask);
        if (it == m_mask_ids.end())
        {
          return false;
        }
        fmt::format_to(std::back_inserter(os), R""(<g mask="url(#m{}-{})">)"", it->second,
                       m_unique_id);
        return true;
      });
}

void RendererSVGPortable::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(os.begin());
  *t_size = os.size();
}

void RendererSVGPortable::page(const Page& t_page)
{
  os.reserve((t_page.dcs.size() + t_page.cps.size()) * 128 + 512);
  fmt::format_to(
      std::back_inserter(os),
      R""(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" class="httpgd" )"");
  fmt::format_to(std::back_inserter(os),
                 R""(width="{:.2f}" height="{:.2f}" viewBox="0 0 {:.2f} {:.2f}">)""
                 "\n<defs>\n",
                 t_page.size.x * m_scale, t_page.size.y * m_scale, t_page.size.x,
                 t_page.size.y);

  const std::string suffix = "-" + m_unique_id;
  write_clip_defs(os, t_page.cps, "", suffix);
  write_defs(os, t_page.dcs, &m_pattern_ids, &m_mask_ids, &m_group_ids, suffix, "",
             [&](const Page& t_tile, const std::string& t_prefix, const char* t_blend)
             { draw_calls(t_tile, t_prefix, t_blend); });
  fmt::format_to(std::back_inserter(os), "</defs>\n");
  fmt::format_to(std::back_inserter(os),
                 R""(<rect width="{:.2f}" height="{:.2f}" stroke="none")"", t_page.size.x,
                 t_page.size.y);
  att_fill_or_none(os, t_page.fill);
  fmt::format_to(std::back_inserter(os), "/>\n");

  draw_calls(t_page, "", nullptr);
  fmt::format_to(std::back_inserter(os), "</svg>");
}

void RendererSVGPortable::visit(const Rect* t_rect)
{
  fmt::format_to(std::back_inserter(os),
                 R""(<rect x="{:.2f}" y="{:.2f}" width="{:.2f}" height="{:.2f}")"",
                 t_rect->rect.x, t_rect->rect.y, t_rect->rect.width, t_rect->rect.height);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "/>");
    return;
  }

  os.push_back(' ');
  att_lineinfo(os, t_rect->line);
  fill(os, t_rect->fill, t_rect->pattern);
  fmt::format_to(std::back_inserter(os), "/>");
}

void RendererSVGPortable::visit(const Text* t_text)
{
  // If we specify the clip path inside <image>, the "transform" also
  // affects the clip path, so we need to specify clip path at an outer level
  // (according to svglite)
  // Keep leading/trailing/repeated spaces, textLength assumes them (no stylesheet here)
  fmt::format_to(std::back_inserter(os), R""(<g><text xml:space="preserve" )"");

  if (t_text->rot == 0.0)
  {
    fmt::format_to(std::back_inserter(os), R""(x="{:.2f}" y="{:.2f}" )"", t_text->pos.x,
                   t_text->pos.y);
  }
  else
  {
    fmt::format_to(std::back_inserter(os),
                   R""(transform="translate({:.2f},{:.2f}) rotate({:.2f})" )"",
                   t_text->pos.x, t_text->pos.y, t_text->rot * -1.0);
  }

  if (t_text->hadj == 0.5)
  {
    fmt::format_to(std::back_inserter(os), R""(text-anchor="middle" )"");
  }
  else if (t_text->hadj == 1)
  {
    fmt::format_to(std::back_inserter(os), R""(text-anchor="end" )"");
  }

  fmt::format_to(std::back_inserter(os), R""(font-family=")"");
  write_font_family(os, t_text->text);
  fmt::format_to(std::back_inserter(os), R""(" font-size="{:.2f}px")"",
                 t_text->text.fontsize);

  if (t_text->text.weight != 400)
  {
    if (t_text->text.weight == 700)
    {
      fmt::format_to(std::back_inserter(os), R""( font-weight="bold")"");
    }
    else
    {
      fmt::format_to(std::back_inserter(os), R""( font-weight="{}")"",
                     t_text->text.weight);
    }
  }
  if (t_text->text.italic)
  {
    fmt::format_to(std::back_inserter(os), R""( font-style="italic")"");
  }
  if (t_text->col != color::rgb(0, 0, 0))
  {
    att_fill_or_none(os, t_text->col);
  }
  if (t_text->text.features.length() > 0)
  {
    fmt::format_to(std::back_inserter(os), R""( font-feature-settings=")"");
    write_xml_escaped(os, t_text->text.features);
    fmt::format_to(std::back_inserter(os), "\"");
  }
  if (t_text->text.txtwidth_px > 0)
  {
    fmt::format_to(std::back_inserter(os),
                   R""( textLength="{:.2f}px" lengthAdjust="spacingAndGlyphs")"",
                   t_text->text.txtwidth_px);
  }
  fmt::format_to(std::back_inserter(os), ">");
  write_xml_escaped(os, t_text->str);
  fmt::format_to(std::back_inserter(os), "</text></g>");
}

void RendererSVGPortable::visit(const Circle* t_circle)
{
  fmt::format_to(std::back_inserter(os),
                 R""(<circle cx="{:.2f}" cy="{:.2f}" r="{:.2f}")"", t_circle->pos.x,
                 t_circle->pos.y, t_circle->radius);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "/>");
    return;
  }

  os.push_back(' ');
  att_lineinfo(os, t_circle->line);
  fill(os, t_circle->fill, t_circle->pattern);
  fmt::format_to(std::back_inserter(os), "/>");
}

void RendererSVGPortable::visit(const Line* t_line)
{
  fmt::format_to(std::back_inserter(os),
                 R""(<line x1="{:.2f}" y1="{:.2f}" x2="{:.2f}" y2="{:.2f}")"",
                 t_line->orig.x, t_line->orig.y, t_line->dest.x, t_line->dest.y);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "/>");
    return;
  }

  os.push_back(' ');
  att_lineinfo(os, t_line->line);
  fmt::format_to(std::back_inserter(os), "/>");
}

void RendererSVGPortable::visit(const Polyline* t_polyline)
{
  fmt::format_to(std::back_inserter(os), "<polyline points=\"");
  for (auto it = t_polyline->points.begin(); it != t_polyline->points.end(); ++it)
  {
    if (it != t_polyline->points.begin())
    {
      fmt::format_to(std::back_inserter(os), " ");
    }
    fmt::format_to(std::back_inserter(os), "{:.2f},{:.2f}", it->x, it->y);
  }
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" fill=\"none\" ");
  att_lineinfo(os, t_polyline->line);
  fmt::format_to(std::back_inserter(os), "/>");
}

void RendererSVGPortable::visit(const Polygon* t_polygon)
{
  fmt::format_to(std::back_inserter(os), "<polygon points=\"");
  for (auto it = t_polygon->points.begin(); it != t_polygon->points.end(); ++it)
  {
    if (it != t_polygon->points.begin())
    {
      fmt::format_to(std::back_inserter(os), " ");
    }
    fmt::format_to(std::back_inserter(os), "{:.2f},{:.2f}", it->x, it->y);
  }
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" ");
  att_lineinfo(os, t_polygon->line);
  fill(os, t_polygon->fill, t_polygon->pattern);
  fmt::format_to(std::back_inserter(os), "/>");
}

void RendererSVGPortable::visit(const Path* t_path)
{
  fmt::format_to(std::back_inserter(os), "<path d=\"");

  auto it_poly = t_path->nper.begin();
  std::size_t left = 0;
  for (auto it = t_path->points.begin(); it != t_path->points.end(); ++it)
  {
    if (left == 0)
    {
      left = (*it_poly) - 1;
      ++it_poly;
      fmt::format_to(std::back_inserter(os), "M{:.2f} {:.2f}", it->x, it->y);
    }
    else
    {
      --left;
      fmt::format_to(std::back_inserter(os), "L{:.2f} {:.2f}", it->x, it->y);

      if (left == 0)
      {
        fmt::format_to(std::back_inserter(os), "Z");
      }
    }
  }

  // Finish path data
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" ");
  att_lineinfo(os, t_path->line);
  fill(os, t_path->fill, t_path->pattern);
  fmt::format_to(std::back_inserter(os), " fill-rule=\"");
  fmt::format_to(std::back_inserter(os), "{}", t_path->winding ? "nonzero" : "evenodd");
  fmt::format_to(std::back_inserter(os), "\"/>");
}

void RendererSVGPortable::visit(const StrokeFill* t_stroke_fill)
{
  fmt::format_to(std::back_inserter(os), "<path d=\"");
  write_outline_data(os, *t_stroke_fill->path);
  if (m_grouped)
  {
    fmt::format_to(std::back_inserter(os), "\"/>");
    return;
  }
  fmt::format_to(std::back_inserter(os), "\" ");
  att_lineinfo(os, t_stroke_fill->line);
  fill(os, t_stroke_fill->fill, t_stroke_fill->pattern);
  fmt::format_to(std::back_inserter(os), R""( fill-rule="{}"/>)"",
                 t_stroke_fill->path->winding ? "nonzero" : "evenodd");
}

void RendererSVGPortable::visit(const GroupUse* t_use)
{
  const auto it = m_group_ids.find(t_use->group);
  if (it != m_group_ids.end())
  {
    write_use(os, it->second, "-" + m_unique_id, t_use->transform);
  }
}

void RendererSVGPortable::visit(const Glyphs* t_glyphs)
{
  if (color::transparent(t_glyphs->col))
  {
    return;
  }
  fmt::memory_buffer d;
  if (write_glyph_data(d, *t_glyphs->run))
  {
    fmt::format_to(std::back_inserter(os), R""(<path d="{}" stroke="none")"",
                   std::string_view(d.data(), d.size()));
    att_fill_or_none(os, t_glyphs->col);
    fmt::format_to(std::back_inserter(os), "/>");
  }
  for_each_glyph_image(*t_glyphs, [&](const Raster& t_raster) { visit(&t_raster); });
}

void RendererSVGPortable::visit(const Raster* t_raster)
{
  // If we specify the clip path inside <image>, the "transform" also
  // affects the clip path, so we need to specify clip path at an outer level
  // (according to svglite)
  fmt::format_to(std::back_inserter(os), "<g><image ");
  fmt::format_to(std::back_inserter(os),
                 R""( x="{:.2f}" y="{:.2f}" width="{:.2f}" height="{:.2f}" )"",
                 t_raster->rect.x, t_raster->rect.y, t_raster->rect.width,
                 t_raster->rect.height);
  fmt::format_to(std::back_inserter(os), R""(preserveAspectRatio="none" )"");
  if (!t_raster->interpolate)
  {
    fmt::format_to(std::back_inserter(os), R""(image-rendering="pixelated" )"");
  }
  if (t_raster->rot != 0)
  {
    fmt::format_to(std::back_inserter(os),
                   R""(transform="rotate({:.2f},{:.2f},{:.2f})" )"", -1.0 * t_raster->rot,
                   t_raster->rect.x, t_raster->rect.y + t_raster->rect.height);
  }
  fmt::format_to(std::back_inserter(os), " xlink:href=\"data:image/png;base64,");
  fmt::format_to(std::back_inserter(os), "{}", raster_base64(*t_raster));
  fmt::format_to(std::back_inserter(os), "\"/></g>");
}

RendererSVGZ::RendererSVGZ(extra_css_ptr t_extra_css)
    : RendererSVG(std::move(t_extra_css))
{
}

void RendererSVGZ::render(const Page& t_page, double t_scale)
{
  RendererSVG::render(t_page, t_scale);

  const uint8_t* buf;
  size_t buf_size;
  RendererSVG::get_data(&buf, &buf_size);

  m_compressed = compr::compress(buf, buf_size);
}

void RendererSVGZ::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = m_compressed.data();
  *t_size = m_compressed.size();
}

RendererSVGZPortable::RendererSVGZPortable() : RendererSVGPortable() {}

void RendererSVGZPortable::render(const Page& t_page, double t_scale)
{
  RendererSVGPortable::render(t_page, t_scale);

  const uint8_t* buf;
  size_t buf_size;
  RendererSVGPortable::get_data(&buf, &buf_size);

  m_compressed = compr::compress(buf, buf_size);
}

void RendererSVGZPortable::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = m_compressed.data();
  *t_size = m_compressed.size();
}

}  // namespace renderers
}  // namespace unigd
