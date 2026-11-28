// P5 draw-list study: dump the last page of a unigd device to a binary file,
// so the standalone prototypes in bench/profiling/p5/ replay the primitive
// stream R really produced. Built only into the probe package (build_probe.R).
//
// Format (little endian, no padding), see p5/dump_format.h for the reader:
//   "P5D1" | f64 w, h | i32 fill | u32 nclip | nclip * (i32 id, f64 x y w h)
//   | u64 ndc | ndc * record
//   record: u8 type | i32 clip_id | type specific fields

#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

#include <cpp11/R.hpp>
#include <cpp11/doubles.hpp>

#include <R_ext/GraphicsEngine.h>
#include <Rinternals.h>

#include <compat/optional.hpp>
#include <unigd_api_v1.h>

#define private public
#define protected public
#include "renderers.h"
#include "unigd_dev.h"
#undef private
#undef protected

using namespace unigd;
using namespace unigd::renderers;

namespace
{
enum : uint8_t
{
  T_RECT = 1,
  T_TEXT,
  T_CIRCLE,
  T_LINE,
  T_POLYLINE,
  T_POLYGON,
  T_PATH,
  T_RASTER
};

struct writer : public draw_call_visitor
{
  std::FILE* f;
  explicit writer(std::FILE* t_f) : f(t_f) {}
  template <class T>
  void w(T v)
  {
    std::fwrite(&v, sizeof(T), 1, f);
  }
  void s(const std::string& v)
  {
    w<uint32_t>(static_cast<uint32_t>(v.size()));
    std::fwrite(v.data(), 1, v.size(), f);
  }
  void line(const LineInfo& l)
  {
    w<int32_t>(l.col);
    w<double>(l.lwd);
    w<int32_t>(l.lty);
    w<int32_t>(l.lend);
    w<int32_t>(l.ljoin);
    w<double>(l.lmitre);
  }
  void pts(const std::vector<gvertex<double>>& p)
  {
    w<uint32_t>(static_cast<uint32_t>(p.size()));
    std::fwrite(p.data(), sizeof(gvertex<double>), p.size(), f);
  }
  void head(uint8_t t, const DrawCall* dc)
  {
    w<uint8_t>(t);
    w<int32_t>(dc->clip_id);
  }
  void visit(const Rect* t) override
  {
    head(T_RECT, t);
    line(t->line);
    w<int32_t>(t->fill);
    w(t->rect);
  }
  void visit(const Text* t) override
  {
    head(T_TEXT, t);
    w<int32_t>(t->col);
    w(t->pos);
    w<double>(t->rot);
    w<double>(t->hadj);
    s(t->str);
    w<int32_t>(t->text.weight);
    s(t->text.features);
    s(t->text.font_family);
    w<double>(t->text.fontsize);
    w<uint8_t>(t->text.italic);
    w<double>(t->text.txtwidth_px);
    s(t->text.font_generic);
    w<uint32_t>(static_cast<uint32_t>(t->text.fallback.size()));
    for (const auto& r : t->text.fallback)
    {
      w<uint64_t>(r.begin);
      w<uint64_t>(r.end);
      s(r.font_family);
    }
  }
  void visit(const Circle* t) override
  {
    head(T_CIRCLE, t);
    line(t->line);
    w<int32_t>(t->fill);
    w(t->pos);
    w<double>(t->radius);
  }
  void visit(const Line* t) override
  {
    head(T_LINE, t);
    line(t->line);
    w(t->orig);
    w(t->dest);
  }
  void visit(const Polyline* t) override
  {
    head(T_POLYLINE, t);
    line(t->line);
    pts(t->points);
  }
  void visit(const Polygon* t) override
  {
    head(T_POLYGON, t);
    line(t->line);
    w<int32_t>(t->fill);
    pts(t->points);
  }
  void visit(const Path* t) override
  {
    head(T_PATH, t);
    line(t->line);
    w<int32_t>(t->fill);
    w<uint8_t>(t->winding);
    w<uint32_t>(static_cast<uint32_t>(t->nper.size()));
    std::fwrite(t->nper.data(), sizeof(int), t->nper.size(), f);
    pts(t->points);
  }
  void visit(const Raster* t) override
  {
    head(T_RASTER, t);
    w<int32_t>(t->wh.x);
    w<int32_t>(t->wh.y);
    w(t->rect);
    w<double>(t->rot);
    w<uint8_t>(t->interpolate);
    std::fwrite(t->raster.data(), sizeof(unsigned int), t->raster.size(), f);
  }
};
}  // namespace

// Writes the last page of device `devnum` to `path`. Returns the number of
// draw calls and clips written.
[[cpp11::register]] cpp11::writable::doubles perf_p5_dump_(int devnum, std::string path)
{
  auto dev = unigd_device::from_device_number(devnum);
  if (!dev) cpp11::stop("not a unigd device");
  std::shared_ptr<Page> page;
  {
    const std::shared_lock<std::shared_timed_mutex> lock(dev->m_data_store->m_store_mutex);
    if (dev->m_data_store->m_pages.empty()) cpp11::stop("no pages");
    page = dev->m_data_store->m_pages.back();
  }
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) cpp11::stop("cannot open %s", path.c_str());
  writer wr(f);
  std::fwrite("P5D1", 1, 4, f);
  wr.w(page->size);
  wr.w<int32_t>(page->fill);
  wr.w<uint32_t>(static_cast<uint32_t>(page->cps.size()));
  for (const auto& c : page->cps)
  {
    wr.w<int32_t>(c.id);
    wr.w(c.rect);
  }
  wr.w<uint64_t>(page->dcs.size());
  for (const auto& dc : page->dcs) dc->visit(&wr);
  std::fclose(f);
  using namespace cpp11::literals;
  return cpp11::writable::doubles({"dcs"_nm = static_cast<double>(page->dcs.size()),
                                   "clips"_nm = static_cast<double>(page->cps.size())});
}
