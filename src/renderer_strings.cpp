#include "renderer_strings.h"

namespace unigd
{
namespace renderers
{

void RendererStrings::render(const Page& t_page, double t_scale)
{
  page(t_page);
}

void RendererStrings::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(os.begin());
  *t_size = os.size();
}

void RendererStrings::page(const Page& t_page)
{
  string_count = 0;
  for_each_draw_call(t_page.dcs, [&](const DrawCall& dc) { dc.visit(this); });
}

void RendererStrings::visit(const Rect* t_rect) {}

void RendererStrings::visit(const Text* t_text)
{
  if (string_count++ > 0)
  {
    fmt::format_to(std::back_inserter(os), "\n");
  }
  fmt::format_to(std::back_inserter(os), "{}", t_text->str);
}

void RendererStrings::visit(const Circle* t_circle) {}

void RendererStrings::visit(const Line* t_line) {}

void RendererStrings::visit(const Polyline* t_polyline) {}

void RendererStrings::visit(const Polygon* t_polygon) {}

void RendererStrings::visit(const Path* t_path) {}

void RendererStrings::visit(const Raster* t_raster) {}

// Text drawn in groups is not listed, like text in tiles and masks.
void RendererStrings::visit(const StrokeFill* t_stroke_fill) {}

void RendererStrings::visit(const GroupUse* t_use) {}

// Glyph IDs are not text: which characters they show is not known.
void RendererStrings::visit(const Glyphs* t_glyphs) {}

}  // namespace renderers
}  // namespace unigd
