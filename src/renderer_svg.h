#ifndef __UNIGD_RENDERER_SVG_H__
#define __UNIGD_RENDERER_SVG_H__

#include <string>
#include <unordered_map>
#include <vector>

#include <fmt/format.h>

#include "renderers.h"

namespace unigd
{
namespace renderers
{
// t_portable: SVG that can be inlined in HTML documents without ID conflicts,
// at the expense of size. Presentation attributes instead of a style block,
// and a random ID (12 hex digits) appended to document-wide IDs.
// t_compress: gzip the output (svgz).
class RendererSVG : public render_target, public draw_call_visitor
{
 public:
  RendererSVG(bool t_portable, bool t_compress, extra_css_ptr t_extra_css = nullptr);
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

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

 private:
  const bool m_portable;
  const bool m_compress;
  extra_css_ptr m_extra_css;
  fmt::memory_buffer os;
  std::vector<uint8_t> m_compressed;
  double m_scale{1};
  std::string m_suffix;   // of document-wide IDs
  bool m_grouped{false};  // inside a style group: write geometry only
  // Number in the ID of each pattern the page uses.
  std::unordered_map<const Pattern*, std::size_t> m_pattern_ids;
  // Number in the ID of each mask the page uses.
  std::unordered_map<const Mask*, std::size_t> m_mask_ids;
  // Number in the ID of each group the page uses.
  std::unordered_map<const Group*, std::size_t> m_group_ids;

  void page(const Page& t_page);
  // t_blend: the mix-blend-mode each draw call is drawn with, or null.
  void draw_calls(const Page& t_page, const std::string& t_clip_prefix,
                  const char* t_blend);
  void defs(const DrawStream& t_dcs);
  void open_style_group(const LineInfo& t_line, bool t_has_fill, color_t t_fill,
                        const Pattern* t_pattern, int t_rule);
  bool open_mask(const Mask* t_mask);
  void style(fmt::memory_buffer& t_os, const LineInfo& t_line, bool t_has_fill,
             color_t t_fill, const Pattern* t_pattern, int t_rule) const;
  void end_shape(const LineInfo& t_line, bool t_has_fill, color_t t_fill,
                 const Pattern* t_pattern, int t_rule);
  void end_unstroked(color_t t_fill);
  void fill(fmt::memory_buffer& t_os, color_t t_fill, const Pattern* t_pattern) const;
  void fill_or_none(fmt::memory_buffer& t_os, color_t t_fill) const;
};

}  // namespace renderers
}  // namespace unigd

#endif /* __UNIGD_RENDERER_SVG_H__ */
