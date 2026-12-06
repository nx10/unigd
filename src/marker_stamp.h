#ifndef __UNIGD_MARKER_STAMP_H__
#define __UNIGD_MARKER_STAMP_H__

#ifndef UNIGD_NO_CAIRO

#include <cairo.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "draw_data.h"

namespace unigd
{
namespace renderers
{
// As the Cairo renderer sets a line (defined there).
void set_linetype(cairo_t* cr, const LineInfo& line);

// Strokes the current path, as cairo_stroke() (defined in the Cairo renderer).
void stroke_path(cairo_t* cr);

// Draws the circles and rects of scatter plots on an ARGB32 image surface
// fast: Cairo draws the coverage of each shape once per size, line and
// subpixel offset, and each marker composites it in its colour as Cairo
// composites a solid colour. Fill and stroke have masks of their own.
// Positions are rounded to 1/sub px and circle radii to 1/16 px. A shape
// is stamped from its second use on; Cairo draws the first.
class MarkerStamp
{
 public:
  static constexpr int sub = 8;  // subpixel offsets per axis

  // Targets t_surface with t_scale pixels per page unit. Stamps nothing if
  // it is not an ARGB32 image surface or stamping is turned off.
  void begin(cairo_surface_t* t_surface, double t_scale);

  // Draw the fill (unless transparent) and the stroke (if t_line draws) of
  // a circle or rect (page units) as the Cairo renderer, clipped to the
  // rectangle t_clip. false, with nothing drawn, if a part is not stamped:
  // first use, too large, beyond the cache, or across the edge of the clip.
  bool circle(gvertex<double> t_center, double t_radius, color_t t_fill,
              const LineInfo& t_line, const grect<double>& t_clip);
  bool rect(const grect<double>& t_rect, color_t t_fill, const LineInfo& t_line,
            const grect<double>& t_clip);

 private:
  enum Kind : int32_t
  {
    CIRCLE_FILL,
    CIRCLE_STROKE,
    RECT_FILL,
    RECT_STROKE
  };

  // A part of a marker apart from its position: circle radius (a) in 1/16
  // px, rect width and height (a, b) in 1/sub px, the line of strokes, and
  // the subpixel offset. No padding, so it hashes and compares as bytes.
  struct Key
  {
    Kind kind;
    int32_t a, b;
    int32_t lty, lend, ljoin;
    double lwd, lmitre;
    int32_t fx, fy;
  };

  struct KeyHash
  {
    std::size_t operator()(const Key& t_key) const;
  };

  struct KeyEq
  {
    bool operator()(const Key& t_a, const Key& t_b) const;
  };

  // Coverage, w x h bytes, from pixel (x0, y0) relative to the anchor
  // pixel; w is 0 if the part covers nothing, -1 if it is not stamped, -2
  // if it was met once (drawn by Cairo).
  struct Mask
  {
    int x0, y0, w, h;
    std::vector<uint8_t> cov;
  };

  struct Part
  {
    Key key;
    color_t col;
  };

  cairo_surface_t* m_surface{nullptr};
  double m_scale{1};
  std::unordered_map<Key, Mask, KeyHash, KeyEq> m_masks;
  std::size_t m_bytes{0};

  // The fill and stroke parts of a marker with the shape of t_key (a fill).
  static int make_parts(Key t_key, color_t t_fill, const LineInfo& t_line, Part* t_parts);
  const Mask* mask(const Key& t_key);
  bool stamp(int t_ix, int t_iy, const Part* t_parts, int t_n,
             const grect<double>& t_clip);
};

// Turns stamping on or off for all renderers (for tests), returns the
// previous setting.
bool set_marker_stamping(bool t_on);

}  // namespace renderers
}  // namespace unigd

#endif /* UNIGD_NO_CAIRO */

#endif /* __UNIGD_MARKER_STAMP_H__ */
