#ifndef __UNIGD_RENDERER_CAIRO_H__
#define __UNIGD_RENDERER_CAIRO_H__

#ifndef UNIGD_NO_CAIRO

#include <cairo.h>
#include <unordered_map>
#include <vector>

#include <fmt/format.h>

#include "draw_data.h"
#include "marker_stamp.h"
#include "renderers.h"

namespace unigd
{
namespace renderers
{
// A box (x0, y0, x1, y1) that holds what Cairo draws of a glyph run.
void glyph_run_box(const GlyphRun& t_run, double* t_box);
// Glyph runs are drawn from their font files (cairo-ft), not their outlines.
bool cairo_ft_glyphs();

class RendererCairo : public draw_call_visitor
{
 public:
  void visit(const Rect* t_rect) override;
  void visit(const Text* t_text) override;
  void visit(const Circle* t_circle) override;
  void visit(const Line* t_line) override;
  void visit(const Polyline* t_polyline) override;
  void visit(const Polygon* t_polygon) override;
  void visit(const Path* t_path) override;
  void visit(const Raster* t_raster) override;
  void visit(const StrokeFill* t_stroke_fill) override;
  void visit(const GroupUse* t_use) override;
  void visit(const Glyphs* t_glyphs) override;

  void render_page(const Page* t_page);

 protected:
  // Draws the page on surface; false if cairo reported an error.
  bool draw(const Page& t_page, double t_scale);
  bool finish();

  cairo_surface_t* surface = nullptr;
  cairo_t* cr = nullptr;

 private:
  // Cairo patterns of the patterns the page uses (null if one can not be
  // drawn), created before drawing.
  std::unordered_map<const Pattern*, cairo_pattern_t*> m_patterns;
  // Device units per point.
  double m_scale{1};

  // A mask as a Cairo pattern in page coordinates (null if it can not be
  // drawn), and the box its content covers.
  struct MaskPattern
  {
    cairo_pattern_t* pattern;
    double x0, y0, x1, y1;
  };

  std::unordered_map<const Mask*, MaskPattern> m_masks;

  // A group as a Cairo pattern in page coordinates (transparent if it draws
  // nothing, null if it can not be drawn), and the box its content covers.
  struct GroupPattern
  {
    cairo_pattern_t* pattern;
    double x0, y0, x1, y1;
  };

  // Groups drawn so far and not freed yet, and how often each is still used
  // on the page being drawn.
  std::unordered_map<const Group*, GroupPattern> m_groups;
  std::unordered_map<const Group*, std::size_t>* m_group_uses{nullptr};
  // The source operator was set to "over" for the shape being drawn.
  bool m_source_over{false};
  // The mask of the draw call being drawn (null if none), and the matrix of
  // its page.
  const MaskPattern* m_mask{nullptr};
  cairo_matrix_t m_page_matrix{};
  // The clip of the draw call being drawn.
  const Clip* m_clip{nullptr};
  MarkerStamp m_stamp;

  // Whether a marker with t_pattern can be stamped (see MarkerStamp).
  bool plain_state(const Pattern* t_pattern) const;
  // Sets t_clip as the clip region (within the current one).
  void clip(const Clip& t_clip);
  void create_patterns(const DrawStream& t_dcs);
  cairo_pattern_t* create_pattern(const Pattern& t_pattern);
  void create_masks(const DrawStream& t_dcs);
  MaskPattern create_mask(const Mask& t_mask);
  GroupPattern create_group(const Group& t_group);
  void free_patterns();
  void free_groups();

  // While drawing in pixels on vector output (a group or mask): patterns and
  // masks of their own, freed afterwards, as tiles and masks drawn for pixels
  // are pixels too.
  class pixel_cache
  {
   public:
    pixel_cache(RendererCairo* t_renderer, bool t_active);
    ~pixel_cache();
    pixel_cache(const pixel_cache&) = delete;
    pixel_cache& operator=(const pixel_cache&) = delete;

   private:
    RendererCairo* m_renderer;
    std::unordered_map<const Pattern*, cairo_pattern_t*> m_patterns;
    std::unordered_map<const Mask*, MaskPattern> m_masks;
  };

  void draw_group(const GroupPattern& t_group, const Transform& t_transform);
  // Appends the outlines of t_path to the current path.
  void outline_path(const ClipPath& t_path);
  // Around each fill, stroke, text, raster and group drawn: R's Cairo device
  // draws each in a group of its own when the operator is clear or source
  // (unbounded, see the guide). false: nothing is left to draw.
  bool begin_op();
  void end_op();
  // Sets the source a shape is filled with, false if it is not filled.
  bool set_fill(color_t t_fill, const Pattern* t_pattern);
  // Fill (keeps the path) and stroke of the current path, through m_mask.
  void fill();
  void stroke();
  // Draws what follows into a group, masked by m_mask in end_mask(). The
  // group is bounded by the box (user coordinates) of what is drawn and the
  // mask's content; false (and nothing to end) if those do not meet.
  bool begin_mask(double t_x0, double t_y0, double t_x1, double t_y1);
  void end_mask();
};

class RendererCairoPng : public render_target, public RendererCairo
{
 public:
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  std::vector<unsigned char> m_render_data{};
};

class RendererCairoPngBase64 : public render_target, public RendererCairo
{
 public:
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  std::string m_buf;
};

class RendererCairoPdf : public render_target, public RendererCairo
{
 public:
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  std::vector<unsigned char> m_render_data{};
};

class RendererCairoPs : public render_target, public RendererCairo
{
 public:
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  fmt::memory_buffer m_os;
};

class RendererCairoEps : public render_target, public RendererCairo
{
 public:
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  fmt::memory_buffer m_os;
};

#ifndef UNIGD_NO_TIFF

class RendererCairoTiff : public render_target, public RendererCairo
{
 public:
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  std::vector<unsigned char> m_render_data{};
};

#endif /* UNIGD_NO_TIFF */

}  // namespace renderers
}  // namespace unigd

#endif /* UNIGD_NO_CAIRO */

#endif /* __UNIGD_RENDERER_CAIRO_H__ */
