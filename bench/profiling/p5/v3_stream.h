// Variant 3: delta-encoded state stream.
//
// Each page is a binary command stream. set-col, set-fill, set-lwd, set-lty,
// set-lend, set-ljoin, set-lmitre, set-clip, set-font and set-fontsize are
// written only when the value a primitive uses differs from the stream state,
// followed by one opcode per primitive with its packed geometry. A renderer
// keeps the state while it decodes; a run is "no set-* between two draws of
// the same type".
//
// Variant 3b (Runs = true) also merges consecutive circles, rects and lines
// with no set-* between them into one record with a count, so a run is one
// record header plus packed geometry.
//
// The stream is stored in chunks of kChunk bytes; a record never spans
// chunks (a larger record gets a chunk of its own). Full chunks are sealed
// (immutable, shared between page copies), so a copy-on-write snapshot
// copies the chunk pointers and the open tail chunk. Fields are written
// unaligned with memcpy.

#ifndef P5_V3_STREAM_H
#define P5_V3_STREAM_H

#include <limits>

#include "common.h"

namespace p5
{
namespace v3
{
constexpr size_t kChunk = 64 * 1024;

enum : uint8_t
{
  OP_COL = 1,
  OP_FILL,
  OP_LWD,
  OP_LTY,
  OP_LEND,
  OP_LJOIN,
  OP_LMITRE,
  OP_CLIP,
  OP_FONT,
  OP_FONTSIZE,
  OP_RECT = 32,
  OP_TEXT,
  OP_CIRCLE,
  OP_LINE,
  OP_POLYLINE,
  OP_POLYGON,
  OP_PATH,
  OP_RASTER,
  // 3b: u32 count, then count packed records
  OP_RECTS = 48,
  OP_CIRCLES,
  OP_LINES
};

inline uint8_t prim_of(uint8_t op)
{
  switch (op)
  {
    case OP_RECT:
    case OP_RECTS:
      return P_RECT;
    case OP_CIRCLE:
    case OP_CIRCLES:
      return P_CIRCLE;
    case OP_LINE:
    case OP_LINES:
      return P_LINE;
    case OP_TEXT:
      return P_TEXT;
    case OP_POLYLINE:
      return P_POLYLINE;
    case OP_POLYGON:
      return P_POLYGON;
    case OP_PATH:
      return P_PATH;
    case OP_RASTER:
      return P_RASTER;
  }
  return 0;
}

struct Chunk
{
  std::unique_ptr<uint8_t[]> d;
  size_t used = 0, cap = 0;
  explicit Chunk(size_t c) : d(new uint8_t[c]), cap(c) {}
  Chunk(const Chunk& o) : d(new uint8_t[o.cap]), used(o.used), cap(o.cap)
  {
    std::memcpy(d.get(), o.d.get(), used);
  }
};

struct State
{
  int32_t clip = 0;
  int32_t col = unigd::renderers::color::rgba(0, 0, 0, 255);
  int32_t fill = 0;
  double lwd = 1;
  int32_t lty = 0, lend = 1, ljoin = 1;
  double lmitre = 10;
  uint32_t font = std::numeric_limits<uint32_t>::max();
  double fontsize = 12;
};

template <class T>
inline T rd(const uint8_t*& p)
{
  T v;
  std::memcpy(&v, p, sizeof(T));
  p += sizeof(T);
  return v;
}

template <class T>
inline void wr(uint8_t*& p, T v)
{
  std::memcpy(p, &v, sizeof(T));
  p += sizeof(T);
}

struct Page
{
  double w = 0, h = 0;
  int32_t fill = 0;
  std::vector<std::shared_ptr<const Chunk>> sealed;
  std::shared_ptr<Chunk> tail;
  ClipTable cps;
  FontTable fonts;
  std::vector<std::string> names;  // fallback font families
  // Encoder state (only the writer needs it).
  State enc;
  size_t run_off = 0;
  uint8_t run_op = 0;

  Page clone() const
  {
    Page p;
    p.w = w, p.h = h, p.fill = fill;
    p.sealed = sealed;
    if (tail) p.tail = std::make_shared<Chunk>(*tail);
    p.cps = cps;
    p.fonts = fonts;
    p.names = names;
    p.enc = enc;
    p.run_off = run_off;
    p.run_op = run_op;
    return p;
  }
  Page deep_clone() const
  {
    Page p = clone();
    for (auto& c : p.sealed) c = std::make_shared<const Chunk>(*c);
    return p;
  }

  template <class F>
  void for_each_chunk(F&& f) const
  {
    for (const auto& c : sealed) f(*c);
    if (tail) f(*tail);
  }
};

// Decodes the stream. on_set(op) after each set-*; on_prim(op, payload,
// count, state) for each primitive record (count > 1 only for 3b runs).
// Returns nothing; payload sizes are computed here.
template <class OnSet, class OnPrim>
inline void walk(const Page& pg, State& st, OnSet&& on_set, OnPrim&& on_prim)
{
  pg.for_each_chunk(
      [&](const Chunk& c)
      {
        const uint8_t* p = c.d.get();
        const uint8_t* end = p + c.used;
        while (p < end)
        {
          const uint8_t op = *p++;
          switch (op)
          {
            case OP_COL:
              st.col = rd<int32_t>(p);
              on_set(op);
              break;
            case OP_FILL:
              st.fill = rd<int32_t>(p);
              on_set(op);
              break;
            case OP_LWD:
              st.lwd = rd<double>(p);
              on_set(op);
              break;
            case OP_LTY:
              st.lty = rd<int32_t>(p);
              on_set(op);
              break;
            case OP_LEND:
              st.lend = rd<uint8_t>(p);
              on_set(op);
              break;
            case OP_LJOIN:
              st.ljoin = rd<uint8_t>(p);
              on_set(op);
              break;
            case OP_LMITRE:
              st.lmitre = rd<double>(p);
              on_set(op);
              break;
            case OP_CLIP:
              st.clip = rd<int32_t>(p);
              on_set(op);
              break;
            case OP_FONT:
              st.font = rd<uint32_t>(p);
              on_set(op);
              break;
            case OP_FONTSIZE:
              st.fontsize = rd<double>(p);
              on_set(op);
              break;
            case OP_CIRCLE:
              on_prim(op, p, 1u, st);
              p += 24;
              break;
            case OP_RECT:
            case OP_LINE:
              on_prim(op, p, 1u, st);
              p += 32;
              break;
            case OP_CIRCLES:
            case OP_RECTS:
            case OP_LINES:
            {
              const uint32_t n = rd<uint32_t>(p);
              on_prim(op, p, n, st);
              p += static_cast<size_t>(n) * (op == OP_CIRCLES ? 24 : 32);
              break;
            }
            case OP_POLYLINE:
            case OP_POLYGON:
            {
              on_prim(op, p, 1u, st);
              const uint32_t n = rd<uint32_t>(p);
              p += static_cast<size_t>(n) * 16;
              break;
            }
            case OP_PATH:
            {
              on_prim(op, p, 1u, st);
              p += 1;
              const uint32_t np = rd<uint32_t>(p);
              p += static_cast<size_t>(np) * 4;
              const uint32_t n = rd<uint32_t>(p);
              p += static_cast<size_t>(n) * 16;
              break;
            }
            case OP_TEXT:
            {
              on_prim(op, p, 1u, st);
              p += 40;
              const uint32_t len = rd<uint32_t>(p);
              p += len;
              const uint16_t nfb = rd<uint16_t>(p);
              p += static_cast<size_t>(nfb) * 12;
              break;
            }
            case OP_RASTER:
            {
              on_prim(op, p, 1u, st);
              const int32_t rw = rd<int32_t>(p);
              const int32_t rh = rd<int32_t>(p);
              p += 40 + 1 + static_cast<size_t>(rw) * rh * 4;
              break;
            }
            default:
              std::abort();
          }
        }
      });
}

template <bool Runs>
struct Builder
{
  Page page;
  explicit Builder(const Source& s)
  {
    page.w = s.w, page.h = s.h, page.fill = s.fill;
    page.cps.clip({0, 0, s.w, s.h});
  }
  void flush() {}

  // Room for k bytes in the tail chunk.
  uint8_t* need(size_t k)
  {
    if (!page.tail || page.tail->used + k > page.tail->cap)
    {
      if (page.tail) page.sealed.push_back(std::move(page.tail));
      page.tail = std::make_shared<Chunk>(k > kChunk ? k : kChunk);
      page.run_op = 0;
    }
    return page.tail->d.get() + page.tail->used;
  }
  void commit(uint8_t* p) { page.tail->used = p - page.tail->d.get(); }

  template <class T>
  void set(uint8_t op, T v)
  {
    uint8_t* p = need(1 + sizeof(T));
    *p++ = op;
    wr<T>(p, v);
    commit(p);
    page.run_op = 0;
  }

  void line_state(const Ev& e)
  {
    State& s = page.enc;
    if (s.col != e.col) set<int32_t>(OP_COL, s.col = e.col);
    if (s.lwd != e.lwd) set<double>(OP_LWD, s.lwd = e.lwd);
    if (s.lty != e.lty) set<int32_t>(OP_LTY, s.lty = e.lty);
    if (s.lend != e.lend) set<uint8_t>(OP_LEND, static_cast<uint8_t>(s.lend = e.lend));
    if (s.ljoin != e.ljoin) set<uint8_t>(OP_LJOIN, static_cast<uint8_t>(s.ljoin = e.ljoin));
    if (s.lmitre != e.lmitre) set<double>(OP_LMITRE, s.lmitre = e.lmitre);
  }

  void clip_state()
  {
    const int32_t c = page.cps.current();
    if (page.enc.clip != c) set<int32_t>(OP_CLIP, page.enc.clip = c);
  }

  // Fixed-size primitive: single record, or (3b) extend the open run.
  void fixed(uint8_t op, uint8_t run_op, const double* g, uint32_t ng)
  {
    const size_t psz = ng * sizeof(double);
    if (Runs)
    {
      Chunk* t = page.tail.get();
      if (page.run_op == run_op && t->used + psz <= t->cap)
      {
        uint8_t* p = t->d.get() + t->used;
        std::memcpy(p, g, psz);
        t->used += psz;
        uint8_t* cnt = t->d.get() + page.run_off;
        uint32_t n;
        std::memcpy(&n, cnt, 4);
        ++n;
        std::memcpy(cnt, &n, 4);
        return;
      }
      uint8_t* p = need(1 + 4 + psz);
      *p++ = run_op;
      const size_t off = p - page.tail->d.get();
      wr<uint32_t>(p, 1);
      std::memcpy(p, g, psz);
      commit(p + psz);
      page.run_off = off;
      page.run_op = run_op;
      return;
    }
    uint8_t* p = need(1 + psz);
    *p++ = op;
    std::memcpy(p, g, psz);
    commit(p + psz);
  }

  void append(const Source& s, const Ev& e)
  {
    if (e.type == P_CLIP)
    {
      page.cps.clip({e.g[0], e.g[1], e.g[2], e.g[3]});
      return;
    }
    clip_state();
    if (uses_line(e.type)) line_state(e);
    if (uses_fill(e.type) && page.enc.fill != e.fill) set<int32_t>(OP_FILL, page.enc.fill = e.fill);
    switch (e.type)
    {
      case P_CIRCLE:
        fixed(OP_CIRCLE, OP_CIRCLES, e.g, 3);
        break;
      case P_RECT:
        fixed(OP_RECT, OP_RECTS, e.g, 4);
        break;
      case P_LINE:
        fixed(OP_LINE, OP_LINES, e.g, 4);
        break;
      case P_POLYLINE:
      case P_POLYGON:
      {
        uint8_t* p = need(1 + 4 + static_cast<size_t>(e.b) * 16);
        *p++ = e.type == P_POLYLINE ? OP_POLYLINE : OP_POLYGON;
        wr<uint32_t>(p, e.b);
        std::memcpy(p, s.pts.data() + e.a, static_cast<size_t>(e.b) * 16);
        commit(p + static_cast<size_t>(e.b) * 16);
        page.run_op = 0;
        break;
      }
      case P_PATH:
      {
        uint8_t* p = need(1 + 1 + 4 + e.d * 4 + 4 + static_cast<size_t>(e.b) * 16);
        *p++ = OP_PATH;
        *p++ = e.flag;
        wr<uint32_t>(p, e.d);
        std::memcpy(p, s.nper.data() + e.c, e.d * 4);
        p += e.d * 4;
        wr<uint32_t>(p, e.b);
        std::memcpy(p, s.pts.data() + e.a, static_cast<size_t>(e.b) * 16);
        commit(p + static_cast<size_t>(e.b) * 16);
        page.run_op = 0;
        break;
      }
      case P_TEXT:
      {
        const auto& t = s.texts[e.a];
        State& st = page.enc;
        if (st.col != e.col) set<int32_t>(OP_COL, st.col = e.col);
        const uint32_t f = page.fonts.intern(s, t.font);
        if (st.font != f) set<uint32_t>(OP_FONT, st.font = f);
        if (st.fontsize != t.fontsize) set<double>(OP_FONTSIZE, st.fontsize = t.fontsize);
        uint8_t* p = need(1 + 40 + 4 + t.str.size() + 2 + t.fallback.size() * 12);
        *p++ = OP_TEXT;
        const double g[5] = {e.g[0], e.g[1], e.g[2], e.g[3], t.width};
        std::memcpy(p, g, 40);
        p += 40;
        wr<uint32_t>(p, static_cast<uint32_t>(t.str.size()));
        std::memcpy(p, t.str.data(), t.str.size());
        p += t.str.size();
        wr<uint16_t>(p, static_cast<uint16_t>(t.fallback.size()));
        for (const auto& r : t.fallback)
        {
          wr<uint32_t>(p, r.begin);
          wr<uint32_t>(p, r.end);
          wr<uint32_t>(p, static_cast<uint32_t>(page.names.size()));
          page.names.push_back(r.family);
        }
        commit(p);
        page.run_op = 0;
        break;
      }
      case P_RASTER:
      {
        const auto& r = s.rasters[e.a];
        const size_t px = r.px.size() * 4;
        uint8_t* p = need(1 + 8 + 40 + 1 + px);
        *p++ = OP_RASTER;
        wr<int32_t>(p, r.w);
        wr<int32_t>(p, r.h);
        std::memcpy(p, e.g, 40);
        p += 40;
        *p++ = r.interpolate;
        std::memcpy(p, r.px.data(), px);
        commit(p + px);
        page.run_op = 0;
        break;
      }
    }
  }
};

inline double visit_noop(const Page& pg)
{
  double acc = 0;
  State st;
  walk(
      pg, st, [](uint8_t) {},
      [&](uint8_t op, const uint8_t* p, uint32_t n, const State&)
      {
        if (op == OP_CIRCLES || op == OP_RECTS || op == OP_LINES)
        {
          const size_t stride = op == OP_CIRCLES ? 24 : 32;
          for (uint32_t i = 0; i < n; ++i)
          {
            const uint8_t* q = p + i * stride;
            acc += rd<double>(q);
          }
          return;
        }
        if (op == OP_POLYLINE || op == OP_POLYGON) p += 4;
        if (op == OP_PATH)
        {
          ++p;
          const uint32_t np = rd<uint32_t>(p);
          p += np * 4 + 4;
        }
        if (op == OP_RASTER) p += 8;
        acc += rd<double>(p);
      });
  return acc;
}

inline Acc visit_full(const Page& pg)
{
  Acc acc;
  State st;
  Prim pr;
  walk(
      pg, st, [](uint8_t) {},
      [&](uint8_t op, const uint8_t* p, uint32_t n, const State& s)
      {
        pr = Prim();
        pr.type = prim_of(op);
        pr.s = {s.clip, s.col, s.fill, s.lwd, s.lty, s.lend, s.ljoin, s.lmitre, s.fontsize};
        switch (op)
        {
          case OP_CIRCLE:
          case OP_RECT:
          case OP_LINE:
          case OP_CIRCLES:
          case OP_RECTS:
          case OP_LINES:
          {
            pr.ng = pr.type == P_CIRCLE ? 3 : 4;
            for (uint32_t i = 0; i < n; ++i)
            {
              std::memcpy(pr.g, p + static_cast<size_t>(i) * pr.ng * 8, pr.ng * 8);
              sink(acc, pr);
            }
            return;
          }
          case OP_POLYLINE:
          case OP_POLYGON:
            pr.npts = rd<uint32_t>(p);
            pr.pts = reinterpret_cast<const gvertex<double>*>(p);
            break;
          case OP_PATH:
            pr.flag = *p++;
            pr.nnper = rd<uint32_t>(p);
            pr.nper = reinterpret_cast<const int*>(p);
            p += pr.nnper * 4;
            pr.npts = rd<uint32_t>(p);
            pr.pts = reinterpret_cast<const gvertex<double>*>(p);
            break;
          case OP_TEXT:
            std::memcpy(pr.g, p, 40);
            pr.ng = 5;
            p += 40;
            pr.nstr = rd<uint32_t>(p);
            pr.str = reinterpret_cast<const char*>(p);
            pr.font = FontView::of(pg.fonts.fonts[s.font]);
            break;
          case OP_RASTER:
          {
            const int32_t rw = rd<int32_t>(p);
            const int32_t rh = rd<int32_t>(p);
            std::memcpy(pr.g, p, 40);
            pr.ng = 5;
            p += 40;
            pr.flag = *p++;
            pr.px = reinterpret_cast<const uint32_t*>(p);
            pr.npx = static_cast<uint32_t>(rw * rh);
            break;
          }
        }
        sink(acc, pr);
      });
  return acc;
}

inline RunStats runs(const Page& pg)
{
  RunStats st;
  State s;
  bool dirty = true;
  uint8_t cur = 0;
  uint64_t len = 0;
  walk(
      pg, s, [&](uint8_t) { dirty = true; },
      [&](uint8_t op, const uint8_t*, uint32_t n, const State&)
      {
        const uint8_t t = prim_of(op);
        if (!dirty && t == cur)
        {
          len += n;
          return;
        }
        if (len) st.add(len);
        cur = t;
        len = n;
        dirty = false;
      });
  if (len) st.add(len);
  return st;
}

inline LatticeStats lattice(const Page& pg)
{
  LatticeStats st;
  State s;
  std::vector<grect<double>> cand;
  bool broken = true;  // a set-* other than set-fill since the last rect
  walk(
      pg, s,
      [&](uint8_t op)
      {
        if (op != OP_FILL) broken = true;
      },
      [&](uint8_t op, const uint8_t* p, uint32_t n, const State& s)
      {
        const bool ok = (op == OP_RECT || op == OP_RECTS) && borderless(s.col, s.lty);
        if (!ok || broken)
        {
          check_lattice(cand, st);
          cand.clear();
        }
        broken = false;
        if (!ok) return;
        for (uint32_t i = 0; i < n; ++i)
        {
          grect<double> r;
          std::memcpy(&r, p + static_cast<size_t>(i) * 32, 32);
          cand.push_back(r);
        }
      });
  check_lattice(cand, st);
  return st;
}

}  // namespace v3
}  // namespace p5

#endif
