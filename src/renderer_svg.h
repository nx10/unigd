#ifndef __UNIGD_RENDERER_SVG_H__
#define __UNIGD_RENDERER_SVG_H__

#include <compat/optional.hpp>
#include <string>
#include <unordered_map>

#include <fmt/format.h>

#include "renderers.h"

namespace unigd
{
namespace renderers
{
class RendererSVG : public render_target, public draw_call_visitor
{
 public:
  explicit RendererSVG(extra_css_ptr t_extra_css);
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

  // Renderer
  void page(const Page& t_page);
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
  fmt::memory_buffer os;
  extra_css_ptr m_extra_css;
  double m_scale;
  bool m_grouped{false};  // inside a style group: write geometry only
  // Number in the ID of each pattern the page uses.
  std::unordered_map<const Pattern*, std::size_t> m_pattern_ids;
  // Number in the ID of each mask the page uses.
  std::unordered_map<const Mask*, std::size_t> m_mask_ids;
  // Number in the ID of each group the page uses.
  std::unordered_map<const Group*, std::size_t> m_group_ids;

  // t_blend: the mix-blend-mode each draw call is drawn with, or null.
  void draw_calls(const Page& t_page, const std::string& t_clip_prefix,
                  const char* t_blend);
  void fill(fmt::memory_buffer& t_os, color_t t_fill, const Pattern* t_pattern) const;
};

/**
 * Produces SVG that can directly be embedded in HTML documents
 * without causing ID conflicts at the expense of larger file size.
 * - Does not use style tags or CDATA embedded CSS.
 * - Appends a random ID (8 hex digits) to document-wide (clipPath) IDs.
 */
class RendererSVGPortable : public render_target, public draw_call_visitor
{
 public:
  RendererSVGPortable();
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

  // Renderer
  void page(const Page& t_page);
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
  fmt::memory_buffer os;
  double m_scale;
  std::string m_unique_id;
  bool m_grouped{false};  // inside a style group: write geometry only
  // Number in the ID of each pattern the page uses.
  std::unordered_map<const Pattern*, std::size_t> m_pattern_ids;
  // Number in the ID of each mask the page uses.
  std::unordered_map<const Mask*, std::size_t> m_mask_ids;
  // Number in the ID of each group the page uses.
  std::unordered_map<const Group*, std::size_t> m_group_ids;

  // t_blend: the mix-blend-mode each draw call is drawn with, or null.
  void draw_calls(const Page& t_page, const std::string& t_clip_prefix,
                  const char* t_blend);
  void fill(fmt::memory_buffer& t_os, color_t t_fill, const Pattern* t_pattern) const;
};

class RendererSVGZ : public RendererSVG
{
 public:
  explicit RendererSVGZ(extra_css_ptr t_extra_css);
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  std::vector<unsigned char> m_compressed;
};

class RendererSVGZPortable : public RendererSVGPortable
{
 public:
  RendererSVGZPortable();
  void render(const Page& t_page, double t_scale) override;
  void get_data(const uint8_t** t_buf, size_t* t_size) const override;

 private:
  std::vector<unsigned char> m_compressed;
};

}  // namespace renderers
}  // namespace unigd

#endif /* __UNIGD_RENDERER_SVG_H__ */
