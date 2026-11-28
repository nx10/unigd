// Draw-list study (P5): shared definitions of the standalone prototypes.
//
// A Source is the primitive stream of one captured page (see probe/p5_dump.cpp)
// as flat device callbacks: what R hands unigd_device::dev_circle() etc. Every
// variant appends from the same Source, and every variant's "full" visit feeds
// the same sink, whose checksum must agree across variants.

#ifndef P5_COMMON_H
#define P5_COMMON_H

#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "draw_data.h"  // unigd's src/, the baseline variant uses it as is

#if defined(__GNUC__)
#define P5_NOINLINE __attribute__((noinline))
#else
#define P5_NOINLINE
#endif

namespace p5
{
using unigd::gvertex;
using unigd::grect;

enum : uint8_t
{
  P_RECT = 1,
  P_TEXT,
  P_CIRCLE,
  P_LINE,
  P_POLYLINE,
  P_POLYGON,
  P_PATH,
  P_RASTER,
  P_CLIP = 100
};

inline bool uses_fill(uint8_t t)
{
  return t == P_RECT || t == P_CIRCLE || t == P_POLYGON || t == P_PATH;
}
inline bool uses_line(uint8_t t) { return t != P_TEXT && t != P_RASTER; }

struct FontDesc
{
  int32_t weight;
  bool italic;
  std::string features, family, generic;
};

struct FallbackRun
{
  uint32_t begin, end;
  std::string family;
};

struct TextSrc
{
  std::string str;
  uint32_t font;  // index into Source::fonts (a device font cache entry)
  double fontsize;
  double width;
  std::vector<FallbackRun> fallback;
};

struct RasterSrc
{
  std::vector<uint32_t> px;
  int32_t w, h;
  bool interpolate;
};

// One device callback.
struct Ev
{
  uint8_t type;
  uint8_t flag;  // path: winding, raster: interpolate
  int32_t col, fill, lty, lend, ljoin;
  double lwd, lmitre;
  // circle x y r | rect x y w h | line x0 y0 x1 y1 | text x y rot hadj |
  // raster x y w h rot | clip x y w h
  double g[5];
  uint32_t a, b;  // poly/path: first point, point count | text/raster: index
  uint32_t c, d;  // path: first nper, npoly
};

struct Source
{
  double w = 0, h = 0;
  int32_t fill = 0;
  std::vector<Ev> ev;
  std::vector<gvertex<double>> pts;
  std::vector<int> nper;
  std::vector<TextSrc> texts;
  std::vector<FontDesc> fonts;
  std::vector<RasterSrc> rasters;
  std::size_t nprims = 0;
};

// The clip list exactly as unigd's Page::clip() builds it, so clip ids agree.
struct ClipTable
{
  std::vector<unigd::renderers::Clip> cps;
  void clip(grect<double> r)
  {
    if (cps.empty() || !cps.back().equals(r))
    {
      cps.push_back({static_cast<int>(cps.size()), r});
    }
  }
  int32_t current() const { return cps.back().id; }
};

// Page-level font table: device font cache entry -> page font id.
struct FontTable
{
  std::vector<FontDesc> fonts;
  std::vector<int32_t> from_src;
  uint32_t intern(const Source& s, uint32_t src_font)
  {
    if (src_font >= from_src.size()) from_src.resize(src_font + 1, -1);
    if (from_src[src_font] < 0)
    {
      from_src[src_font] = static_cast<int32_t>(fonts.size());
      fonts.push_back(s.fonts[src_font]);
    }
    return static_cast<uint32_t>(from_src[src_font]);
  }
};

// Full style of one primitive, as a renderer needs it.
struct Style
{
  int32_t clip;
  int32_t col, fill;
  double lwd;
  int32_t lty, lend, ljoin;
  double lmitre;
  double fontsize;
};

struct FontView
{
  int32_t weight;
  bool italic;
  uint32_t family_len, features_len, generic_len;
  static FontView of(const FontDesc& f)
  {
    return {f.weight, f.italic, static_cast<uint32_t>(f.family.size()),
            static_cast<uint32_t>(f.features.size()),
            static_cast<uint32_t>(f.generic.size())};
  }
};

// A primitive with its full style reconstructed, as handed to a renderer.
struct Prim
{
  uint8_t type = 0;
  uint8_t flag = 0;
  Style s{};
  double g[5]{};
  uint32_t ng = 0;
  const gvertex<double>* pts = nullptr;
  uint32_t npts = 0;
  const int* nper = nullptr;
  uint32_t nnper = 0;
  const char* str = nullptr;
  uint32_t nstr = 0;
  FontView font{};
  const uint32_t* px = nullptr;
  uint32_t npx = 0;
};

struct Acc
{
  uint64_t h = 1469598103934665603ull;
  uint64_t n = 0;
};

inline void mix(Acc& a, uint64_t v) { a.h = (a.h ^ v) * 1099511628211ull; }
inline uint64_t dbits(double d)
{
  uint64_t u;
  std::memcpy(&u, &d, 8);
  return u;
}

// Stand-in renderer: reads everything a renderer reads. Out of line so the
// work is the same for every variant.
P5_NOINLINE void sink(Acc& a, const Prim& p);

// Runs: maximal sequences of same-type primitives with the same full style
// (and clip). What P6 (marker stamping) and P7 (WebGL batches) consume.
struct RunStats
{
  uint64_t runs = 0;
  uint64_t prims = 0;
  uint64_t longest = 0;
  uint64_t prims_in_runs_ge64 = 0;
  void add(uint64_t len)
  {
    ++runs;
    prims += len;
    if (len > longest) longest = len;
    if (len >= 64) prims_in_runs_ge64 += len;
  }
};

// P5b: lattice candidates are maximal sequences of consecutive borderless
// rects with the same clip and line style; only the fill may vary.
struct LatticeStats
{
  uint64_t candidates = 0;       // sequences of >= 4 such rects
  uint64_t rects = 0;            // rects in candidates
  uint64_t lattice_rects = 0;    // in candidates that are a grid (tol 1e-6 px)
  uint64_t lattice_full = 0;     // ... with every grid cell present
  uint64_t size_exact_rects = 0; // in candidates whose w and h are bit-equal
  uint64_t largest_nx = 0, largest_ny = 0;
  double max_size_dev = 0, max_pos_dev = 0;  // over grid-shaped candidates
  double fill_frac = 0;                      // of the largest lattice
};

inline bool borderless(int32_t col, int32_t lty)
{
  return unigd::renderers::color::transparent(col) || lty == -1;
}

void check_lattice(std::vector<grect<double>>& r, LatticeStats& st);

}  // namespace p5

#endif
