#include "marker_stamp.h"

#ifndef UNIGD_NO_CAIRO

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace unigd
{
namespace renderers
{
namespace
{
std::atomic<bool> stamping_on{true};

constexpr double pi = 3.14159265358979323846;
// Markers up to this many pixels per side are stamped.
constexpr int max_side = 256;
// Cache size per render.
constexpr std::size_t max_bytes = std::size_t{32} << 20;
// Mask::w of a shape met once, whose mask is not made yet.
constexpr int seen_once = -2;
// Positions beyond this many pixels are not stamped (and not rounded).
constexpr double max_coord = 1 << 20;

// Channel arithmetic of pixman (pixman-combine32.h), on premultiplied ARGB.
inline uint32_t mul_un8x4(uint32_t t_x, uint32_t t_a)
{
  uint32_t rb = (t_x & 0xff00ff) * t_a + 0x800080;
  rb = ((rb + ((rb >> 8) & 0xff00ff)) >> 8) & 0xff00ff;
  uint32_t ag = ((t_x >> 8) & 0xff00ff) * t_a + 0x800080;
  ag = (ag + ((ag >> 8) & 0xff00ff)) & 0xff00ff00;
  return rb | ag;
}

inline uint32_t add_un8x4(uint32_t t_x, uint32_t t_y)
{
  uint32_t rb = (t_x & 0xff00ff) + (t_y & 0xff00ff);
  rb = (rb | (0x10000100 - ((rb >> 8) & 0xff00ff))) & 0xff00ff;
  uint32_t ag = ((t_x >> 8) & 0xff00ff) + ((t_y >> 8) & 0xff00ff);
  ag = (ag | (0x10000100 - ((ag >> 8) & 0xff00ff))) & 0xff00ff;
  return rb | (ag << 8);
}

// A colour as Cairo's solid source pixel (cairo-color.c, 16 bit, then the
// high byte).
inline uint32_t premultiplied(color_t t_col)
{
  const uint32_t a = color::alpha(t_col);
  const auto ch = [a](uint32_t t_c) -> uint32_t
  {
    if (a == color::byte_mask)
    {
      return t_c;
    }
    const double v = (t_c / 255.0) * (a / 255.0);
    return static_cast<uint32_t>(v * 65535.0 + 0.5) >> 8;
  };
  return (a << 24) | (ch(color::red(t_col)) << 16) | (ch(color::green(t_col)) << 8) |
         ch(color::blue(t_col));
}

// t_v (device pixels) in 1/sub px, false if it is too far out to stamp.
inline bool quantise(double t_v, int64_t* t_q)
{
  if (!(std::fabs(t_v) < max_coord))
  {
    return false;
  }
  *t_q = static_cast<int64_t>(std::floor(t_v * MarkerStamp::sub + 0.5));
  return true;
}

inline int floor_div(int64_t t_q)
{
  return static_cast<int>((t_q - (t_q & (MarkerStamp::sub - 1))) / MarkerStamp::sub);
}
}  // namespace

std::size_t MarkerStamp::KeyHash::operator()(const Key& t_key) const
{
  // Words of the key mixed by multiplication (as in FxHash).
  uint64_t w[sizeof(Key) / 8];
  std::memcpy(w, &t_key, sizeof(Key));
  uint64_t h = 0;
  for (const uint64_t v : w)
  {
    h = ((h << 5 | h >> 59) ^ v) * 0x517cc1b727220a95ULL;
  }
  return static_cast<std::size_t>(h ^ (h >> 32));
}

bool MarkerStamp::KeyEq::operator()(const Key& t_a, const Key& t_b) const
{
  return std::memcmp(&t_a, &t_b, sizeof(Key)) == 0;
}

bool set_marker_stamping(bool t_on)
{
  return stamping_on.exchange(t_on);
}

void MarkerStamp::begin(cairo_surface_t* t_surface, double t_scale)
{
  m_surface = nullptr;
  if (stamping_on && cairo_surface_get_type(t_surface) == CAIRO_SURFACE_TYPE_IMAGE &&
      cairo_image_surface_get_format(t_surface) == CAIRO_FORMAT_ARGB32 &&
      std::isfinite(t_scale) && t_scale > 0)
  {
    m_surface = t_surface;
  }
  if (t_scale != m_scale)
  {
    m_masks.clear();
    m_bytes = 0;
  }
  m_scale = t_scale;
}

bool MarkerStamp::circle(gvertex<double> t_center, double t_radius, color_t t_fill,
                         const LineInfo& t_line, const grect<double>& t_clip)
{
  int64_t qx = 0, qy = 0;
  const double r = t_radius * m_scale * 16;
  if (m_surface == nullptr || !quantise(t_center.x * m_scale, &qx) ||
      !quantise(t_center.y * m_scale, &qy) || !(2 * r < max_side * 16))
  {
    return false;
  }
  Key key{};
  key.kind = CIRCLE_FILL;
  key.a = static_cast<int32_t>(std::lround(r));
  key.fx = static_cast<int32_t>(qx & (sub - 1));
  key.fy = static_cast<int32_t>(qy & (sub - 1));
  Part parts[2];
  const int n = make_parts(key, t_fill, t_line, parts);
  return stamp(floor_div(qx), floor_div(qy), parts, n, t_clip);
}

bool MarkerStamp::rect(const grect<double>& t_rect, color_t t_fill,
                       const LineInfo& t_line, const grect<double>& t_clip)
{
  // Both edges are rounded, so rects that meet still meet.
  int64_t qx0 = 0, qy0 = 0, qx1 = 0, qy1 = 0;
  if (m_surface == nullptr || !quantise(t_rect.x * m_scale, &qx0) ||
      !quantise(t_rect.y * m_scale, &qy0) ||
      !quantise((t_rect.x + t_rect.width) * m_scale, &qx1) ||
      !quantise((t_rect.y + t_rect.height) * m_scale, &qy1) ||
      qx1 - qx0 > max_side * sub || qy1 - qy0 > max_side * sub)
  {
    return false;
  }
  Key key{};
  key.kind = RECT_FILL;
  key.a = static_cast<int32_t>(qx1 - qx0);
  key.b = static_cast<int32_t>(qy1 - qy0);
  key.fx = static_cast<int32_t>(qx0 & (sub - 1));
  key.fy = static_cast<int32_t>(qy0 & (sub - 1));
  Part parts[2];
  const int n = make_parts(key, t_fill, t_line, parts);
  return stamp(floor_div(qx0), floor_div(qy0), parts, n, t_clip);
}

int MarkerStamp::make_parts(Key t_key, color_t t_fill, const LineInfo& t_line,
                            Part* t_parts)
{
  int n = 0;
  if (!color::transparent(t_fill))
  {
    t_parts[n++] = {t_key, t_fill};
  }
  if (!color::transparent(t_line.col) && t_line.lty != LineInfo::LTY::BLANK)
  {
    t_key.kind = t_key.kind == CIRCLE_FILL ? CIRCLE_STROKE : RECT_STROKE;
    t_key.lty = t_line.lty;
    t_key.lend = t_line.lend;
    t_key.ljoin = t_line.ljoin;
    t_key.lwd = t_line.lwd;
    t_key.lmitre = t_line.lmitre;
    t_parts[n++] = {t_key, t_line.col};
  }
  return n;
}

const MarkerStamp::Mask* MarkerStamp::mask(const Key& t_key)
{
  static_assert(sizeof(Key) == 48, "Key has padding");
  const auto it = m_masks.find(t_key);
  if (it != m_masks.end() && it->second.w != seen_once)
  {
    return it->second.w < 0 ? nullptr : &it->second;
  }
  if (m_bytes > max_bytes)
  {
    return nullptr;
  }
  if (it == m_masks.end())
  {
    // Cairo draws a shape the first time: one-off sizes (bars, treemap
    // tiles) are not worth a mask.
    m_masks.emplace(t_key, Mask{0, 0, seen_once, 0, {}});
    m_bytes += sizeof(Mask) + sizeof(Key);
    return nullptr;
  }
  Mask m{0, 0, -1, 0, {}};
  const bool stroke = t_key.kind == CIRCLE_STROKE || t_key.kind == RECT_STROKE;
  const bool circle = t_key.kind == CIRCLE_FILL || t_key.kind == CIRCLE_STROKE;
  // Room for the stroke with its caps and joins, and antialiasing.
  const double lw = stroke ? std::max(t_key.lwd, 0.01) / 96 * 72 * m_scale : 0;
  const int pad = lw < max_side ? static_cast<int>(std::ceil(lw)) + 2 : 0;
  const double r = t_key.a / 16.0;
  const int rx = circle ? static_cast<int>(std::ceil(r)) : 0;
  const int w = circle ? 2 * rx + 2 * pad + 1 : t_key.a / sub + 2 * pad + 2;
  const int h = circle ? w : t_key.b / sub + 2 * pad + 2;
  const int x0 = -rx - pad;
  const int y0 = x0;
  if (lw < max_side)
  {
    cairo_surface_t* img = cairo_image_surface_create(CAIRO_FORMAT_A8, w, h);
    cairo_t* c = cairo_create(img);
    cairo_translate(c, -x0 + t_key.fx / static_cast<double>(sub),
                    -y0 + t_key.fy / static_cast<double>(sub));
    cairo_scale(c, m_scale, m_scale);
    if (circle)
    {
      cairo_arc(c, 0, 0, r / m_scale, 0, 2 * pi);
    }
    else
    {
      cairo_rectangle(c, 0, 0, t_key.a / (sub * m_scale), t_key.b / (sub * m_scale));
    }
    if (stroke)
    {
      const LineInfo line{0,
                          t_key.lwd,
                          t_key.lty,
                          static_cast<LineInfo::GC_lineend>(t_key.lend),
                          static_cast<LineInfo::GC_linejoin>(t_key.ljoin),
                          t_key.lmitre};
      set_linetype(c, line);
      cairo_stroke(c);
    }
    else
    {
      cairo_fill(c);
    }
    const bool ok = cairo_status(c) == CAIRO_STATUS_SUCCESS;
    cairo_destroy(c);
    cairo_surface_flush(img);
    if (ok && cairo_surface_status(img) == CAIRO_STATUS_SUCCESS)
    {
      // Trimmed to what the part covers.
      const unsigned char* data = cairo_image_surface_get_data(img);
      const int stride = cairo_image_surface_get_stride(img);
      int bx0 = w, by0 = h, bx1 = 0, by1 = 0;
      for (int y = 0; y < h; ++y)
      {
        for (int x = 0; x < w; ++x)
        {
          if (data[std::ptrdiff_t{stride} * y + x] != 0)
          {
            bx0 = std::min(bx0, x);
            by0 = std::min(by0, y);
            bx1 = std::max(bx1, x + 1);
            by1 = std::max(by1, y + 1);
          }
        }
      }
      m.x0 = x0 + bx0;
      m.y0 = y0 + by0;
      m.w = std::max(bx1 - bx0, 0);
      m.h = std::max(by1 - by0, 0);
      m.cov.resize(static_cast<std::size_t>(m.w) * m.h);
      for (int y = 0; y < m.h; ++y)
      {
        std::memcpy(m.cov.data() + static_cast<std::size_t>(m.w) * y,
                    data + std::ptrdiff_t{stride} * (by0 + y) + bx0,
                    static_cast<std::size_t>(m.w));
      }
    }
    cairo_surface_destroy(img);
  }
  m_bytes += m.cov.size();
  it->second = std::move(m);
  return it->second.w < 0 ? nullptr : &it->second;
}

bool MarkerStamp::stamp(int t_ix, int t_iy, const Part* t_parts, int t_n,
                        const grect<double>& t_clip)
{
  const double sw = cairo_image_surface_get_width(m_surface);
  const double sh = cairo_image_surface_get_height(m_surface);
  // The pixels the clip covers in whole, and in part (Cairo clips a
  // rectangle with antialiasing).
  const double cx0 = t_clip.x * m_scale;
  const double cy0 = t_clip.y * m_scale;
  const double cx1 = (t_clip.x + t_clip.width) * m_scale;
  const double cy1 = (t_clip.y + t_clip.height) * m_scale;
  const double in[4] = {std::max(std::ceil(cx0), 0.0), std::max(std::ceil(cy0), 0.0),
                        std::min(std::floor(cx1), sw), std::min(std::floor(cy1), sh)};
  const double out[4] = {std::max(std::floor(cx0), 0.0), std::max(std::floor(cy0), 0.0),
                         std::min(std::ceil(cx1), sw), std::min(std::ceil(cy1), sh)};
  const Mask* masks[2] = {nullptr, nullptr};
  for (int i = 0; i < t_n; ++i)
  {
    const Mask* m = mask(t_parts[i].key);
    if (m == nullptr)
    {
      return false;
    }
    const double x0 = static_cast<double>(t_ix) + m->x0;
    const double y0 = static_cast<double>(t_iy) + m->y0;
    const double x1 = x0 + m->w;
    const double y1 = y0 + m->h;
    if (m->w == 0 || x1 <= out[0] || y1 <= out[1] || x0 >= out[2] || y0 >= out[3])
    {
      continue;  // draws nothing
    }
    if (x0 < in[0] || y0 < in[1] || x1 > in[2] || y1 > in[3])
    {
      return false;
    }
    masks[i] = m;
  }
  unsigned char* data = nullptr;
  int stride = 0;
  for (int i = 0; i < t_n; ++i)
  {
    const Mask* m = masks[i];
    if (m == nullptr)
    {
      continue;
    }
    if (data == nullptr)
    {
      cairo_surface_flush(m_surface);
      data = cairo_image_surface_get_data(m_surface);
      stride = cairo_image_surface_get_stride(m_surface);
    }
    // As pixman composites a solid source through an a8 mask with "over".
    const uint32_t src = premultiplied(t_parts[i].col);
    const bool opaque = (src >> 24) == 0xff;
    const int px = t_ix + m->x0;
    const int py = t_iy + m->y0;
    for (int y = 0; y < m->h; ++y)
    {
      auto* row =
          reinterpret_cast<uint32_t*>(data + std::ptrdiff_t{stride} * (py + y)) + px;
      const uint8_t* cov = m->cov.data() + static_cast<std::size_t>(m->w) * y;
      for (int x = 0; x < m->w; ++x)
      {
        const uint32_t a = cov[x];
        if (a == 0)
        {
          continue;
        }
        if (a == 0xff && opaque)
        {
          row[x] = src;
          continue;
        }
        const uint32_t s = a == 0xff ? src : mul_un8x4(src, a);
        row[x] = add_un8x4(s, mul_un8x4(row[x], 0xff - (s >> 24)));
      }
    }
    cairo_surface_mark_dirty_rectangle(m_surface, px, py, m->w, m->h);
  }
  return true;
}

}  // namespace renderers
}  // namespace unigd

#endif /* UNIGD_NO_CAIRO */
