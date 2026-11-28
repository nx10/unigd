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
  int rule{-1};  // fill-rule: -1 not written, 0 evenodd, 1 nonzero
};

static inline bool same_style(const shape_style& a, const shape_style& b)
{
  return a.shape && b.shape && a.line.col == b.line.col && a.line.lwd == b.line.lwd &&
         a.line.lty == b.line.lty && a.line.lend == b.line.lend &&
         a.line.ljoin == b.line.ljoin && a.line.lmitre == b.line.lmitre &&
         a.has_fill == b.has_fill && a.fill == b.fill && a.rule == b.rule;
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

  void visit(const Rect* t_rect) override { set(t_rect->line, true, t_rect->fill, -1); }

  void visit(const Text*) override {}

  void visit(const Circle* t_circle) override
  {
    set(t_circle->line, true, t_circle->fill, -1);
  }

  void visit(const Line* t_line) override { set(t_line->line, false, 0, -1); }

  void visit(const Polyline* t_polyline) override
  {
    set(t_polyline->line, m_portable, 0, -1);
  }

  void visit(const Polygon* t_polygon) override
  {
    set(t_polygon->line, true, t_polygon->fill, -1);
  }

  void visit(const Path* t_path) override
  {
    set(t_path->line, true, t_path->fill, t_path->winding ? 1 : 0);
  }

  void visit(const Raster*) override {}

 private:
  void set(const LineInfo& t_line, bool t_has_fill, color_t t_fill, int t_rule)
  {
    m_style.shape = true;
    m_style.line = t_line;
    // CSS styles omit a transparent fill
    m_style.has_fill = t_has_fill && (m_portable || color::alpha(t_fill) != 0);
    m_style.fill = m_style.has_fill ? t_fill : 0;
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
// shapes are visited with *t_grouped set.
template <typename OpenClip, typename OpenGroup>
static void write_draw_calls(fmt::memory_buffer& os, const Page& t_page,
                             draw_call_visitor* t_renderer, bool* t_grouped,
                             bool t_portable, OpenClip t_open_clip,
                             OpenGroup t_open_group)
{
  style_reader reader(t_portable);
  clip_id_t last_id = t_page.cps.front().id;
  t_open_clip(last_id, true);
  // The draw call and the one after it, decoded into alternating views.
  DrawViews views[2];
  int cur = 0;
  DrawCursor cursor(t_page.dcs);
  const DrawCall* dc = cursor.next(views[cur]);
  while (dc != nullptr)
  {
    if (dc->clip_id != last_id)
    {
      t_open_clip(dc->clip_id, false);
      last_id = dc->clip_id;
    }
    const shape_style style = reader.read(dc);
    const DrawCall* next = cursor.next(views[1 - cur]);
    const auto joins = [&](const DrawCall* t_dc)
    {
      return t_dc != nullptr && t_dc->clip_id == last_id &&
             same_style(reader.read(t_dc), style);
    };
    if (style.shape && joins(next))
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
      dc->visit(t_renderer);
      os.push_back('\n');
    }
    dc = next;
    cur = 1 - cur;
  }
  fmt::format_to(std::back_inserter(os), "</g>\n</svg>");
}

RendererSVG::RendererSVG(extra_css_ptr t_extra_css)
    : os(), m_extra_css(std::move(t_extra_css))
{
}

void RendererSVG::render(const Page& t_page, double t_scale)
{
  m_scale = t_scale;
  this->page(t_page);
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
  fmt::format_to(std::back_inserter(os), "  ]]></style>\n");

  for (const auto& cp : t_page.cps)
  {
    fmt::format_to(
        std::back_inserter(os),
        R""(<clipPath id="c{:d}"><rect x="{:.2f}" y="{:.2f}" width="{:.2f}" height="{:.2f}"/></clipPath>)""
        "\n",
        cp.id, cp.rect.x, cp.rect.y, cp.rect.width, cp.rect.height);
  }
  fmt::format_to(std::back_inserter(os),
                 "</defs>\n"
                 R""(<rect width="{:.2f}" height="{:.2f}" style="stroke: none;)"",
                 t_page.size.x, t_page.size.y);

  css_fill_or_none(os, t_page.fill);

  fmt::format_to(std::back_inserter(os), R""("/>)""
                                         "\n");

  write_draw_calls(
      os, t_page, this, &m_grouped, false,
      [&](clip_id_t t_id, bool t_first)
      {
        fmt::format_to(std::back_inserter(os),
                       R""({}<g clip-path="url(#c{:d})">)""
                       "\n",
                       t_first ? "" : "</g>", t_id);
      },
      [&](const shape_style& t_style)
      {
        fmt::memory_buffer style;
        css_lineinfo(style, t_style.line);
        if (t_style.has_fill)
        {
          css_fill_or_omit(style, t_style.fill);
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
      });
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
  css_fill_or_omit(os, t_circle->fill);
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
  css_fill_or_omit(os, t_rect->fill);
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
  css_fill_or_omit(os, t_polygon->fill);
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
  css_fill_or_omit(os, t_path->fill);
  fmt::format_to(std::back_inserter(os), "fill-rule: ");
  fmt::format_to(std::back_inserter(os), "{}", t_path->winding ? "nonzero" : "evenodd");
  fmt::format_to(std::back_inserter(os), ";\"/>");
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
  this->page(t_page);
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

  for (const auto& cp : t_page.cps)
  {
    fmt::format_to(
        std::back_inserter(os),
        R""(<clipPath id="c{:d}-{}"><rect x="{:.2f}" y="{:.2f}" width="{:.2f}" height="{:.2f}"/></clipPath>)""
        "\n",
        cp.id, m_unique_id, cp.rect.x, cp.rect.y, cp.rect.width, cp.rect.height);
  }
  fmt::format_to(std::back_inserter(os), "</defs>\n");
  fmt::format_to(std::back_inserter(os),
                 R""(<rect width="{:.2f}" height="{:.2f}" stroke="none")"", t_page.size.x,
                 t_page.size.y);
  att_fill_or_none(os, t_page.fill);
  fmt::format_to(std::back_inserter(os), "/>\n");

  write_draw_calls(
      os, t_page, this, &m_grouped, true,
      [&](clip_id_t t_id, bool t_first)
      {
        fmt::format_to(std::back_inserter(os),
                       R""({}<g clip-path="url(#c{:d}-{})">)""
                       "\n",
                       t_first ? "" : "</g>", t_id, m_unique_id);
      },
      [&](const shape_style& t_style)
      {
        fmt::format_to(std::back_inserter(os), "<g ");
        att_lineinfo(os, t_style.line);
        if (t_style.has_fill)
        {
          att_fill_or_none(os, t_style.fill);
        }
        if (t_style.rule >= 0)
        {
          fmt::format_to(std::back_inserter(os), R""( fill-rule="{}")"",
                         t_style.rule == 1 ? "nonzero" : "evenodd");
        }
        fmt::format_to(std::back_inserter(os), ">\n");
      });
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
  att_fill_or_none(os, t_rect->fill);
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
  att_fill_or_none(os, t_circle->fill);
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
  att_fill_or_none(os, t_polygon->fill);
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
  att_fill_or_none(os, t_path->fill);
  fmt::format_to(std::back_inserter(os), " fill-rule=\"");
  fmt::format_to(std::back_inserter(os), "{}", t_path->winding ? "nonzero" : "evenodd");
  fmt::format_to(std::back_inserter(os), "\"/>");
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
