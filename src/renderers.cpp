
#include "renderers.h"

#include "renderer_cairo.h"
#include "renderer_json.h"
#include "renderer_meta.h"
#include "renderer_strings.h"
#include "renderer_svg.h"
#include "renderer_tikz.h"

namespace unigd
{
namespace renderers
{

static std::unordered_map<std::string, renderer_map_entry> renderer_map = {
    {"svg",
     {{"svg", "image/svg+xml", ".svg", "SVG", "plot", "Scalable Vector Graphics (SVG).",
       true},
      [](const extra_css_ptr& t_extra_css)
      { return std::make_unique<renderers::RendererSVG>(false, false, t_extra_css); }}},
    {"svgp",
     {{"svgp", "image/svg+xml", ".svg", "Portable SVG", "plot",
       "Version of the SVG renderer that produces portable SVGs.", true},
      [](const extra_css_ptr&)
      { return std::make_unique<renderers::RendererSVG>(true, false); }}},
    {"json",
     {{"json", "application/json", ".json", "JSON", "plot",
       "Plot data serialized to JSON format.", true},
      [](const extra_css_ptr&) { return std::make_unique<renderers::RendererJSON>(); }}},
    {"tikz",
     {{"tikz", "text/plain", ".tex", "TikZ", "plot", "LaTeX TikZ code.", true},
      [](const extra_css_ptr&) { return std::make_unique<renderers::RendererTikZ>(); }}},
    {"strings",
     {{"strings", "text/plain", ".txt", "Strings", "data",
       "List of strings contained in plot.", true},
      [](const extra_css_ptr&)
      { return std::make_unique<renderers::RendererStrings>(); }}},
    {"meta",
     {{"meta", "application/json", ".json", "Meta", "data", "Plot meta information.",
       true},
      [](const extra_css_ptr&) { return std::make_unique<renderers::RendererMeta>(); }}},
    {"svgz",
     {{"svgz", "image/svg+xml", ".svgz", "SVGZ", "plot",
       "Compressed Scalable Vector Graphics (SVGZ).", false},
      [](const extra_css_ptr& t_extra_css)
      { return std::make_unique<renderers::RendererSVG>(false, true, t_extra_css); }}},
    {"svgzp",
     {{"svgzp", "image/svg+xml", ".svgz", "Portable SVGZ", "plot",
       "Version of the SVG renderer that produces portable SVGZs.", false},
      [](const extra_css_ptr&)
      { return std::make_unique<renderers::RendererSVG>(true, true); }}}

#ifndef UNIGD_NO_CAIRO
    ,
    {"ps",
     {
         {"ps", "application/postscript", ".ps", "PS", "plot", "PostScript (PS).", true},
         [](const extra_css_ptr&)
         {
           return std::make_unique<renderers::RendererCairoVector>(
               renderers::RendererCairoVector::Kind::PS);
         },
     }},
    {"eps",
     {{"eps", "application/postscript", ".eps", "EPS", "plot",
       "Encapsulated PostScript (EPS).", true},
      [](const extra_css_ptr&)
      {
        return std::make_unique<renderers::RendererCairoVector>(
            renderers::RendererCairoVector::Kind::EPS);
      }}},

    {"png",
     {{"png", "image/png", ".png", "PNG", "plot", "Portable Network Graphics (PNG).",
       false},
      [](const extra_css_ptr&)
      { return std::make_unique<renderers::RendererCairoPng>(false); }}},

    {"png-base64",
     {{"png-base64", "text/plain", ".txt", "Base64 PNG", "plot",
       "Base64 encoded Portable Network Graphics (PNG).", true},
      [](const extra_css_ptr&)
      { return std::make_unique<renderers::RendererCairoPng>(true); }}},

    {"pdf",
     {{"pdf", "application/pdf", ".pdf", "PDF", "plot",
       "Adobe Portable Document Format (PDF).", false},
      [](const extra_css_ptr&)
      {
        return std::make_unique<renderers::RendererCairoVector>(
            renderers::RendererCairoVector::Kind::PDF);
      }}},

#ifndef UNIGD_NO_TIFF
    {"tiff",
     {{"tiff", "image/tiff", ".tiff", "TIFF", "plot", "Tagged Image File Format (TIFF).",
       false},
      [](const extra_css_ptr&)
      { return std::make_unique<renderers::RendererCairoTiff>(); }}}
#endif /* UNIGD_NO_TIFF */

#endif /* UNIGD_NO_CAIRO */
};

bool find(const std::string& id, renderer_map_entry* renderer)
{
  const auto it = renderer_map.find(id);
  if (it != renderer_map.end())
  {
    *renderer = it->second;
    return true;
  }
  return false;
}

bool find_info(const std::string& id, unigd_renderer_info* renderer)
{
  renderer_map_entry renderer_str;
  if (find(id, &renderer_str))
  {
    *renderer = renderer_str.info;
    return true;
  }
  return false;
}

const std::unordered_map<std::string, renderer_map_entry>* renderers()
{
  return &renderer_map;
}

}  // namespace renderers
}  // namespace unigd
