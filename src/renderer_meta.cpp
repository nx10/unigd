#include "renderer_meta.h"

#include "renderer_json.h"  // for num()

namespace unigd
{
namespace renderers
{
void RendererMeta::render(const Page& t_page, double t_scale)
{
  m_scale = t_scale;
  page(t_page);
}

void RendererMeta::get_data(const uint8_t** t_buf, size_t* t_size) const
{
  *t_buf = reinterpret_cast<const uint8_t*>(os.begin());
  *t_size = os.size();
}

void RendererMeta::page(const Page& t_page)
{
  const DrawStats s = t_page.stats();
  fmt::format_to(
      std::back_inserter(os),
      "{{\n "
      R""("id": "{}", "w": {:.2f}, "h": {:.2f}, "scale": {:.2f}, "clips": {}, "draw_calls": {},)""
      "\n "
      R""("stats": {{"markers": {}, "rects": {}, "segments": {}, "paths": {}, "vertices": {}, )""
      R""("texts": {}, "text_bytes": {}, "glyph_runs": {}, "glyphs": {}, "glyph_points": {}, )""
      R""("rasters": {}, "raster_pixels": {}, "group_uses": {}}})""
      "\n}}",
      t_page.id, num(t_page.size.x), num(t_page.size.y), num(m_scale), t_page.cps.size(),
      t_page.dcs.size(), s.markers, s.rects, s.segments, s.paths, s.vertices, s.texts,
      s.text_bytes, s.glyph_runs, s.glyphs, s.glyph_points, s.rasters, s.raster_pixels,
      s.group_uses);
}

}  // namespace renderers
}  // namespace unigd
