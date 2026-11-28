// Variant 2: structure-of-arrays same-style batches.
//
// Consecutive primitives of the same type, clip and full style go into one
// batch; any change starts a new batch. A batch keeps its style once and its
// fixed-size geometry field-major (x[] y[] r[] ... in one allocation that
// doubles as it grows); variable-size data (points, strings, pixels) goes to
// a side structure. Batches live in segments of at most kSegElems primitives
// or kSegBatches batches. A full segment is sealed (immutable, shared between
// page copies), so a copy-on-write snapshot copies the segment pointers and
// deep-copies only the open segment. A batch that reaches the segment limit is
// split, so batch count >= run count.

#ifndef P5_V2_BATCHES_H
#define P5_V2_BATCHES_H

#include <algorithm>

#include "common.h"

namespace p5
{
namespace v2
{
constexpr uint32_t kSegElems = 65536;
constexpr uint32_t kSegBatches = 4096;

struct Key
{
  uint8_t type;
  int32_t clip;
  int32_t col, fill;
  double lwd;
  int32_t lty, lend, ljoin;
  double lmitre;
  uint32_t font;
  double fontsize;
};

inline bool same(const Key& a, const Key& b)
{
  return a.type == b.type && a.clip == b.clip && a.col == b.col && a.fill == b.fill &&
         a.lwd == b.lwd && a.lty == b.lty && a.lend == b.lend && a.ljoin == b.ljoin &&
         a.lmitre == b.lmitre && a.font == b.font && a.fontsize == b.fontsize;
}

inline bool same_but_fill(const Key& a, const Key& b)
{
  Key c = b;
  c.fill = a.fill;
  return same(a, c);
}

inline uint32_t nfields(uint8_t t)
{
  switch (t)
  {
    case P_RECT:
    case P_LINE:
      return 4;
    case P_CIRCLE:
      return 3;
    case P_TEXT:  // x y rot hadj width
    case P_RASTER:  // x y w h rot
      return 5;
    default:
      return 0;
  }
}

struct Var
{
  std::vector<uint32_t> off;  // n+1 point offsets
  std::vector<gvertex<double>> pts;
  std::vector<uint32_t> nper_off;
  std::vector<int> nper;
  std::vector<uint8_t> winding;
  std::string str;
  std::vector<uint32_t> str_off;
  std::vector<std::pair<uint32_t, FallbackRun>> fallback;
  std::vector<RasterSrc> rasters;
};

struct Batch
{
  Key k;
  uint32_t n = 0, cap = 0;
  std::unique_ptr<double[]> soa;
  std::unique_ptr<Var> var;

  const double* field(uint32_t f) const { return soa.get() + static_cast<size_t>(f) * cap; }
  double* field(uint32_t f) { return soa.get() + static_cast<size_t>(f) * cap; }

  void grow(uint32_t nf)
  {
    const uint32_t nc = cap ? cap * 2 : 1;
    std::unique_ptr<double[]> s(new double[static_cast<size_t>(nf) * nc]);
    for (uint32_t f = 0; f < nf; ++f)
    {
      std::memcpy(s.get() + static_cast<size_t>(f) * nc, field(f), n * sizeof(double));
    }
    soa = std::move(s);
    cap = nc;
  }

  Batch clone() const
  {
    Batch b;
    b.k = k;
    b.n = n;
    b.cap = cap;
    const uint32_t nf = nfields(k.type);
    if (soa)
    {
      b.soa.reset(new double[static_cast<size_t>(nf) * cap]);
      std::memcpy(b.soa.get(), soa.get(), static_cast<size_t>(nf) * cap * sizeof(double));
    }
    if (var) b.var.reset(new Var(*var));
    return b;
  }
};

struct Segment
{
  std::vector<Batch> b;
  uint32_t elems = 0;
  Segment clone() const
  {
    Segment s;
    s.elems = elems;
    s.b.reserve(b.size());
    for (const auto& x : b) s.b.push_back(x.clone());
    return s;
  }
};

struct Page
{
  double w = 0, h = 0;
  int32_t fill = 0;
  std::vector<std::shared_ptr<const Segment>> sealed;
  Segment open;
  ClipTable cps;
  FontTable fonts;

  // Copy-on-write snapshot: shares the sealed segments.
  Page clone() const
  {
    Page p;
    p.w = w, p.h = h, p.fill = fill;
    p.sealed = sealed;
    p.open = open.clone();
    p.cps = cps;
    p.fonts = fonts;
    return p;
  }
  // Copy of everything (no sharing).
  Page deep_clone() const
  {
    Page p = clone();
    for (auto& s : p.sealed) s = std::make_shared<const Segment>(s->clone());
    return p;
  }

  template <class F>
  void for_each_batch(F&& f) const
  {
    for (const auto& s : sealed)
      for (const auto& b : s->b) f(b);
    for (const auto& b : open.b) f(b);
  }
};

struct Builder
{
  Page page;
  explicit Builder(const Source& s)
  {
    page.w = s.w, page.h = s.h, page.fill = s.fill;
    page.cps.clip({0, 0, s.w, s.h});
  }
  void flush() {}

  Batch& batch_for(const Key& k)
  {
    Segment& o = page.open;
    if (o.elems >= kSegElems || o.b.size() >= kSegBatches)
    {
      page.sealed.push_back(std::make_shared<const Segment>(std::move(o)));
      o = Segment();
    }
    if (o.b.empty() || !same(o.b.back().k, k))
    {
      o.b.emplace_back();
      Batch& b = o.b.back();
      b.k = k;
      const uint8_t t = k.type;
      if (t == P_POLYLINE || t == P_POLYGON || t == P_PATH || t == P_TEXT || t == P_RASTER)
      {
        b.var.reset(new Var());
        if (t == P_TEXT)
          b.var->str_off.push_back(0);
        else if (t != P_RASTER)
          b.var->off.push_back(0);
        if (t == P_PATH) b.var->nper_off.push_back(0);
      }
    }
    ++o.elems;
    return o.b.back();
  }

  void push_fixed(Batch& b, const double* g)
  {
    const uint32_t nf = nfields(b.k.type);
    if (b.n == b.cap) b.grow(nf);
    for (uint32_t f = 0; f < nf; ++f) b.field(f)[b.n] = g[f];
    ++b.n;
  }

  void append(const Source& s, const Ev& e)
  {
    if (e.type == P_CLIP)
    {
      page.cps.clip({e.g[0], e.g[1], e.g[2], e.g[3]});
      return;
    }
    Key k{};
    k.type = e.type;
    k.clip = page.cps.current();
    if (e.type == P_TEXT)
    {
      const auto& t = s.texts[e.a];
      k.col = e.col;
      k.font = page.fonts.intern(s, t.font);
      k.fontsize = t.fontsize;
    }
    else if (e.type != P_RASTER)
    {
      k.col = e.col, k.lwd = e.lwd, k.lty = e.lty, k.lend = e.lend, k.ljoin = e.ljoin,
      k.lmitre = e.lmitre;
      if (uses_fill(e.type)) k.fill = e.fill;
    }
    Batch& b = batch_for(k);
    switch (e.type)
    {
      case P_CIRCLE:
      case P_RECT:
      case P_LINE:
        push_fixed(b, e.g);
        break;
      case P_POLYLINE:
      case P_POLYGON:
      case P_PATH:
      {
        Var& v = *b.var;
        v.pts.insert(v.pts.end(), s.pts.begin() + e.a, s.pts.begin() + e.a + e.b);
        v.off.push_back(static_cast<uint32_t>(v.pts.size()));
        if (e.type == P_PATH)
        {
          v.nper.insert(v.nper.end(), s.nper.begin() + e.c, s.nper.begin() + e.c + e.d);
          v.nper_off.push_back(static_cast<uint32_t>(v.nper.size()));
          v.winding.push_back(e.flag);
        }
        ++b.n;
        break;
      }
      case P_TEXT:
      {
        const auto& t = s.texts[e.a];
        const double g[5] = {e.g[0], e.g[1], e.g[2], e.g[3], t.width};
        const uint32_t idx = b.n;
        push_fixed(b, g);
        Var& v = *b.var;
        v.str += t.str;
        v.str_off.push_back(static_cast<uint32_t>(v.str.size()));
        for (const auto& r : t.fallback) v.fallback.push_back({idx, r});
        break;
      }
      case P_RASTER:
      {
        push_fixed(b, e.g);
        b.var->rasters.push_back(s.rasters[e.a]);
        break;
      }
    }
  }
};

inline double visit_noop(const Page& p)
{
  double acc = 0;
  p.for_each_batch(
      [&](const Batch& b)
      {
        if (nfields(b.k.type))
        {
          const double* x = b.field(0);
          for (uint32_t i = 0; i < b.n; ++i) acc += x[i];
        }
        else
        {
          for (uint32_t i = 0; i < b.n; ++i) acc += b.var->pts[b.var->off[i]].x;
        }
      });
  return acc;
}

inline Acc visit_full(const Page& p)
{
  Acc acc;
  Prim pr;
  p.for_each_batch(
      [&](const Batch& b)
      {
        const Key& k = b.k;
        pr = Prim();
        pr.type = k.type;
        pr.s = {k.clip, k.col, k.fill, k.lwd, k.lty, k.lend, k.ljoin, k.lmitre, k.fontsize};
        const uint32_t nf = nfields(k.type);
        pr.ng = k.type == P_TEXT ? 5 : nf;
        if (k.type == P_TEXT) pr.font = FontView::of(p.fonts.fonts[k.font]);
        for (uint32_t i = 0; i < b.n; ++i)
        {
          for (uint32_t f = 0; f < nf; ++f) pr.g[f] = b.field(f)[i];
          switch (k.type)
          {
            case P_POLYLINE:
            case P_POLYGON:
            case P_PATH:
              pr.pts = b.var->pts.data() + b.var->off[i];
              pr.npts = b.var->off[i + 1] - b.var->off[i];
              if (k.type == P_PATH)
              {
                pr.nper = b.var->nper.data() + b.var->nper_off[i];
                pr.nnper = b.var->nper_off[i + 1] - b.var->nper_off[i];
                pr.flag = b.var->winding[i];
              }
              break;
            case P_TEXT:
              pr.str = b.var->str.data() + b.var->str_off[i];
              pr.nstr = b.var->str_off[i + 1] - b.var->str_off[i];
              break;
            case P_RASTER:
              pr.px = b.var->rasters[i].px.data();
              pr.npx = static_cast<uint32_t>(b.var->rasters[i].px.size());
              pr.flag = b.var->rasters[i].interpolate;
              break;
          }
          sink(acc, pr);
        }
      });
  return acc;
}

// Batches already are runs; only batches split at a segment edge join.
inline RunStats runs(const Page& p)
{
  RunStats st;
  const Key* cur = nullptr;
  uint64_t len = 0;
  p.for_each_batch(
      [&](const Batch& b)
      {
        if (cur && same(*cur, b.k))
        {
          len += b.n;
          return;
        }
        if (len) st.add(len);
        cur = &b.k;
        len = b.n;
      });
  if (len) st.add(len);
  return st;
}

inline LatticeStats lattice(const Page& p)
{
  LatticeStats st;
  std::vector<grect<double>> cand;
  const Key* first = nullptr;
  p.for_each_batch(
      [&](const Batch& b)
      {
        const bool ok = b.k.type == P_RECT && borderless(b.k.col, b.k.lty);
        if (!(ok && first && same_but_fill(*first, b.k)))
        {
          check_lattice(cand, st);
          cand.clear();
          first = ok ? &b.k : nullptr;
        }
        if (ok)
        {
          const double *x = b.field(0), *y = b.field(1), *w = b.field(2), *h = b.field(3);
          for (uint32_t i = 0; i < b.n; ++i) cand.push_back({x[i], y[i], w[i], h[i]});
        }
      });
  check_lattice(cand, st);
  return st;
}

}  // namespace v2
}  // namespace p5

#endif
