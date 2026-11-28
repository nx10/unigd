#ifndef __UNIGD_RENDERERS_H__
#define __UNIGD_RENDERERS_H__

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

#include "draw_data.h"
#include "unigd_external.h"

namespace unigd
{
namespace renderers
{
// regex for refactoring:
// ([Rr]ect|[Tt]ext|[Cc]ircle|[Ll]ine|[Pp]olyline|[Pp]olygon|[Pp]ath|[Rr]aster)

class render_target : public ex::render_data
{
 public:
  virtual void render(const Page& t_page, double t_scale) = 0;

  // False if the last render() could not produce valid output.
  bool ok() const { return m_ok; }

 protected:
  bool m_ok{true};
};

// CSS for the style block of renderers that have one (svg, svgz), shared by
// all renders of a device. nullptr: none.
using extra_css_ptr = std::shared_ptr<const std::string>;

using renderer_gen =
    std::function<std::unique_ptr<render_target>(const extra_css_ptr& t_extra_css)>;

struct renderer_map_entry
{
  unigd_renderer_info info;
  renderer_gen generator;
};

bool find(const std::string& id, renderer_map_entry* renderer);
bool find_generator(const std::string& id, renderer_gen* renderer);
bool find_info(const std::string& id, unigd_renderer_info* renderer);
const std::unordered_map<std::string, renderer_map_entry>* renderers();
}  // namespace renderers

}  // namespace unigd

#endif /* __UNIGD_RENDERERS_H__ */
