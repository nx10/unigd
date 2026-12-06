#ifndef __UNIGD_RENDERER_JSON_H__
#define __UNIGD_RENDERER_JSON_H__

#include <cmath>
#include <unordered_map>

#include <fmt/format.h>

#include "renderers.h"

namespace unigd
{
namespace renderers
{
// Number that prints as null when not finite, so JSON output stays valid.
struct jnum
{
  double v;
};

inline jnum num(double t_v)
{
  return {t_v};
}

class RendererJSON : public render_target, public draw_call_visitor
{
 public:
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
  // Index of each pattern of the stream being written.
  std::unordered_map<const Pattern*, std::size_t> m_pattern_index;
  // Index of each mask of the stream being written.
  std::unordered_map<const Mask*, std::size_t> m_mask_index;
  // Index of each group of the stream being written.
  std::unordered_map<const Group*, std::size_t> m_group_index;

  void draw_calls(const Page& t_page, const char* t_indent);
  void outlines(const ClipPath& t_path, const char* t_indent);
  void patterns(const DrawStream& t_dcs, const char* t_indent);
  void masks(const DrawStream& t_dcs, const char* t_indent);
  void groups(const DrawStream& t_dcs, const char* t_indent);
  void fill(color_t t_fill, const Pattern* t_pattern);
};

}  // namespace renderers
}  // namespace unigd

template <>
struct fmt::formatter<unigd::renderers::jnum> : fmt::formatter<double>
{
  auto format(unigd::renderers::jnum t_n, fmt::format_context& t_ctx) const
  {
    if (!std::isfinite(t_n.v))
    {
      return fmt::format_to(t_ctx.out(), "null");
    }
    return fmt::formatter<double>::format(t_n.v, t_ctx);
  }
};

#endif /* __UNIGD_RENDERER_JSON_H__ */
