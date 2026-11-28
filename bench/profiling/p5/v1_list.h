// Variant 1, baseline: unigd's draw list as shipped (src/draw_data.h). One
// heap-allocated shared_ptr<const DrawCall> per primitive. Appends go through
// a device-side buffer that is moved into the page on clip changes and at the
// end, as unigd_device::put()/flush_dc_buffer() do.

#ifndef P5_V1_LIST_H
#define P5_V1_LIST_H

#include "common.h"

namespace p5
{
namespace v1
{
using namespace unigd::renderers;

struct Builder
{
  Page page;
  std::vector<std::shared_ptr<DrawCall>> buf;
  explicit Builder(const Source& s) : page(0, {s.w, s.h}) { page.fill = s.fill; }

  void flush()
  {
    if (!buf.empty())
    {
      page.put(std::move(buf));
      buf = std::vector<std::shared_ptr<DrawCall>>();
    }
  }

  void append(const Source& s, const Ev& e)
  {
    auto li = [&]
    {
      return LineInfo{e.col,
                      e.lwd,
                      e.lty,
                      static_cast<LineInfo::GC_lineend>(e.lend),
                      static_cast<LineInfo::GC_linejoin>(e.ljoin),
                      e.lmitre};
    };
    switch (e.type)
    {
      case P_CLIP:
        flush();
        page.clip({e.g[0], e.g[1], e.g[2], e.g[3]});
        break;
      case P_CIRCLE:
        buf.emplace_back(
            std::make_shared<Circle>(li(), e.fill, gvertex<double>{e.g[0], e.g[1]}, e.g[2]));
        break;
      case P_RECT:
        buf.emplace_back(std::make_shared<Rect>(
            li(), e.fill, grect<double>{e.g[0], e.g[1], e.g[2], e.g[3]}));
        break;
      case P_LINE:
        buf.emplace_back(std::make_shared<Line>(li(), gvertex<double>{e.g[0], e.g[1]},
                                                gvertex<double>{e.g[2], e.g[3]}));
        break;
      case P_POLYLINE:
        buf.emplace_back(std::make_shared<Polyline>(
            li(), std::vector<gvertex<double>>(s.pts.begin() + e.a,
                                               s.pts.begin() + e.a + e.b)));
        break;
      case P_POLYGON:
        buf.emplace_back(std::make_shared<Polygon>(
            li(), e.fill,
            std::vector<gvertex<double>>(s.pts.begin() + e.a, s.pts.begin() + e.a + e.b)));
        break;
      case P_PATH:
        buf.emplace_back(std::make_shared<Path>(
            li(), e.fill,
            std::vector<gvertex<double>>(s.pts.begin() + e.a, s.pts.begin() + e.a + e.b),
            std::vector<int>(s.nper.begin() + e.c, s.nper.begin() + e.c + e.d), e.flag != 0));
        break;
      case P_TEXT:
      {
        const auto& t = s.texts[e.a];
        const auto& f = s.fonts[t.font];
        std::vector<FontRun> runs;
        runs.reserve(t.fallback.size());
        for (const auto& r : t.fallback) runs.push_back({r.begin, r.end, r.family});
        buf.emplace_back(std::make_shared<Text>(
            e.col, gvertex<double>{e.g[0], e.g[1]}, std::string(t.str), e.g[2], e.g[3],
            TextInfo{f.weight, f.features, f.family, t.fontsize, f.italic, t.width, f.generic,
                     std::move(runs)}));
        break;
      }
      case P_RASTER:
      {
        const auto& r = s.rasters[e.a];
        buf.emplace_back(std::make_shared<Raster>(
            std::vector<unsigned int>(r.px.begin(), r.px.end()), gvertex<int>{r.w, r.h},
            grect<double>{e.g[0], e.g[1], e.g[2], e.g[3]}, e.g[4], r.interpolate));
        break;
      }
    }
  }
};

struct Noop : public draw_call_visitor
{
  double acc = 0;
  void visit(const Rect* t) override { acc += t->rect.x; }
  void visit(const Text* t) override { acc += t->pos.x; }
  void visit(const Circle* t) override { acc += t->pos.x; }
  void visit(const Line* t) override { acc += t->orig.x; }
  void visit(const Polyline* t) override { acc += t->points[0].x; }
  void visit(const Polygon* t) override { acc += t->points[0].x; }
  void visit(const Path* t) override { acc += t->points[0].x; }
  void visit(const Raster* t) override { acc += t->rect.x; }
};

inline double visit_noop(const Page& p)
{
  Noop v;
  for (const auto& dc : p.dcs) dc->visit(&v);
  return v.acc;
}

// Reconstructs each primitive's full style, as the renderers' visitors do.
struct Full : public draw_call_visitor
{
  Acc acc;
  Prim p;
  void line(const DrawCall* dc, const LineInfo& l)
  {
    p = Prim();
    p.s.clip = dc->clip_id;
    p.s.col = l.col;
    p.s.lwd = l.lwd;
    p.s.lty = l.lty;
    p.s.lend = l.lend;
    p.s.ljoin = l.ljoin;
    p.s.lmitre = l.lmitre;
  }
  void visit(const Rect* t) override
  {
    line(t, t->line);
    p.type = P_RECT;
    p.s.fill = t->fill;
    p.g[0] = t->rect.x, p.g[1] = t->rect.y, p.g[2] = t->rect.width, p.g[3] = t->rect.height;
    p.ng = 4;
    sink(acc, p);
  }
  void visit(const Text* t) override
  {
    p = Prim();
    p.type = P_TEXT;
    p.s.clip = t->clip_id;
    p.s.col = t->col;
    p.s.fontsize = t->text.fontsize;
    p.font = {t->text.weight, t->text.italic, static_cast<uint32_t>(t->text.font_family.size()),
              static_cast<uint32_t>(t->text.features.size()),
              static_cast<uint32_t>(t->text.font_generic.size())};
    p.g[0] = t->pos.x, p.g[1] = t->pos.y, p.g[2] = t->rot, p.g[3] = t->hadj,
    p.g[4] = t->text.txtwidth_px;
    p.ng = 5;
    p.str = t->str.data();
    p.nstr = static_cast<uint32_t>(t->str.size());
    sink(acc, p);
  }
  void visit(const Circle* t) override
  {
    line(t, t->line);
    p.type = P_CIRCLE;
    p.s.fill = t->fill;
    p.g[0] = t->pos.x, p.g[1] = t->pos.y, p.g[2] = t->radius;
    p.ng = 3;
    sink(acc, p);
  }
  void visit(const Line* t) override
  {
    line(t, t->line);
    p.type = P_LINE;
    p.g[0] = t->orig.x, p.g[1] = t->orig.y, p.g[2] = t->dest.x, p.g[3] = t->dest.y;
    p.ng = 4;
    sink(acc, p);
  }
  void visit(const Polyline* t) override
  {
    line(t, t->line);
    p.type = P_POLYLINE;
    p.pts = t->points.data();
    p.npts = static_cast<uint32_t>(t->points.size());
    sink(acc, p);
  }
  void visit(const Polygon* t) override
  {
    line(t, t->line);
    p.type = P_POLYGON;
    p.s.fill = t->fill;
    p.pts = t->points.data();
    p.npts = static_cast<uint32_t>(t->points.size());
    sink(acc, p);
  }
  void visit(const Path* t) override
  {
    line(t, t->line);
    p.type = P_PATH;
    p.s.fill = t->fill;
    p.flag = t->winding;
    p.pts = t->points.data();
    p.npts = static_cast<uint32_t>(t->points.size());
    p.nper = t->nper.data();
    p.nnper = static_cast<uint32_t>(t->nper.size());
    sink(acc, p);
  }
  void visit(const Raster* t) override
  {
    p = Prim();
    p.type = P_RASTER;
    p.s.clip = t->clip_id;
    p.flag = t->interpolate;
    p.g[0] = t->rect.x, p.g[1] = t->rect.y, p.g[2] = t->rect.width, p.g[3] = t->rect.height,
    p.g[4] = t->rot;
    p.ng = 5;
    p.px = t->raster.data();
    p.npx = static_cast<uint32_t>(t->raster.size());
    sink(acc, p);
  }
};

inline Acc visit_full(const Page& p)
{
  Full v;
  for (const auto& dc : p.dcs) dc->visit(&v);
  return v.acc;
}

// Style key of a draw call, read through a visitor (as RendererSVG's
// style_reader does). Strings are compared by value.
struct Key
{
  uint8_t type = 0;
  int32_t clip = 0;
  const LineInfo* line = nullptr;
  int32_t fill = 0;
  int32_t col = 0;
  const TextInfo* text = nullptr;
};

inline bool same_line(const LineInfo& a, const LineInfo& b)
{
  return a.col == b.col && a.lwd == b.lwd && a.lty == b.lty && a.lend == b.lend &&
         a.ljoin == b.ljoin && a.lmitre == b.lmitre;
}

inline bool same_key(const Key& a, const Key& b)
{
  if (a.type != b.type || a.clip != b.clip) return false;
  if (a.type == P_TEXT)
  {
    return a.col == b.col && a.text->fontsize == b.text->fontsize &&
           a.text->weight == b.text->weight && a.text->italic == b.text->italic &&
           a.text->font_family == b.text->font_family &&
           a.text->features == b.text->features &&
           a.text->font_generic == b.text->font_generic;
  }
  if (a.type == P_RASTER) return true;
  return same_line(*a.line, *b.line) && a.fill == b.fill;
}

struct KeyReader : public draw_call_visitor
{
  Key k;
  const Rect* rect = nullptr;
  Key read(const DrawCall* dc)
  {
    k = Key();
    rect = nullptr;
    k.clip = dc->clip_id;
    dc->visit(this);
    return k;
  }
  void visit(const Rect* t) override
  {
    k.type = P_RECT, k.line = &t->line, k.fill = t->fill;
    rect = t;
  }
  void visit(const Text* t) override { k.type = P_TEXT, k.col = t->col, k.text = &t->text; }
  void visit(const Circle* t) override { k.type = P_CIRCLE, k.line = &t->line, k.fill = t->fill; }
  void visit(const Line* t) override { k.type = P_LINE, k.line = &t->line; }
  void visit(const Polyline* t) override { k.type = P_POLYLINE, k.line = &t->line; }
  void visit(const Polygon* t) override
  {
    k.type = P_POLYGON, k.line = &t->line, k.fill = t->fill;
  }
  void visit(const Path* t) override { k.type = P_PATH, k.line = &t->line, k.fill = t->fill; }
  void visit(const Raster*) override { k.type = P_RASTER; }
};

inline RunStats runs(const Page& p)
{
  RunStats st;
  KeyReader rd;
  Key cur;
  uint64_t len = 0;
  for (const auto& dc : p.dcs)
  {
    Key k = rd.read(dc.get());
    if (len > 0 && same_key(k, cur))
    {
      ++len;
      continue;
    }
    if (len > 0) st.add(len);
    cur = k;
    len = 1;
  }
  if (len > 0) st.add(len);
  return st;
}

inline LatticeStats lattice(const Page& p)
{
  LatticeStats st;
  KeyReader rd;
  std::vector<grect<double>> cand;
  Key first;
  auto close = [&]
  {
    check_lattice(cand, st);
    cand.clear();
  };
  for (const auto& dc : p.dcs)
  {
    Key k = rd.read(dc.get());
    const bool ok = k.type == P_RECT && borderless(k.line->col, k.line->lty);
    if (ok && !cand.empty() && k.clip == first.clip && same_line(*k.line, *first.line))
    {
      cand.push_back(rd.rect->rect);
      continue;
    }
    close();
    if (ok)
    {
      first = k;
      cand.push_back(rd.rect->rect);
    }
  }
  close();
  return st;
}

}  // namespace v1
}  // namespace p5

#endif
