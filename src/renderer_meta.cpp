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
  fmt::format_to(
      std::back_inserter(os),
      "{{\n "
      R""("id": "{}", "w": {:.2f}, "h": {:.2f}, "scale": {:.2f}, "clips": {}, "draw_calls": {})""
      "\n}}",
      t_page.id, num(t_page.size.x), num(t_page.size.y), num(m_scale), t_page.cps.size(),
      t_page.dcs.size());
}

}  // namespace renderers
}  // namespace unigd
