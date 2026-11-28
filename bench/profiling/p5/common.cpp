#include "common.h"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace p5
{
void sink(Acc& a, const Prim& p)
{
  ++a.n;
  mix(a, p.type);
  mix(a, static_cast<uint32_t>(p.s.clip));
  if (uses_line(p.type))
  {
    mix(a, static_cast<uint32_t>(p.s.col));
    mix(a, dbits(p.s.lwd));
    mix(a, static_cast<uint32_t>(p.s.lty));
    mix(a, static_cast<uint32_t>(p.s.lend));
    mix(a, static_cast<uint32_t>(p.s.ljoin));
    mix(a, dbits(p.s.lmitre));
  }
  if (uses_fill(p.type)) mix(a, static_cast<uint32_t>(p.s.fill));
  if (p.type == P_TEXT)
  {
    mix(a, static_cast<uint32_t>(p.s.col));
    mix(a, dbits(p.s.fontsize));
    mix(a, static_cast<uint32_t>(p.font.weight));
    mix(a, p.font.italic);
    mix(a, p.font.family_len);
    mix(a, p.font.features_len);
    mix(a, p.font.generic_len);
    for (uint32_t i = 0; i < p.nstr; ++i) mix(a, static_cast<uint8_t>(p.str[i]));
  }
  mix(a, p.flag);
  for (uint32_t i = 0; i < p.ng; ++i) mix(a, dbits(p.g[i]));
  for (uint32_t i = 0; i < p.npts; ++i)
  {
    double x, y;
    std::memcpy(&x, reinterpret_cast<const char*>(p.pts + i), 8);
    std::memcpy(&y, reinterpret_cast<const char*>(p.pts + i) + 8, 8);
    mix(a, dbits(x));
    mix(a, dbits(y));
  }
  for (uint32_t i = 0; i < p.nnper; ++i)
  {
    int v;
    std::memcpy(&v, reinterpret_cast<const char*>(p.nper + i), 4);
    mix(a, static_cast<uint32_t>(v));
  }
  if (p.npx)
  {
    uint32_t v;
    std::memcpy(&v, p.px, 4);
    mix(a, v);
    mix(a, p.npx);
  }
}

// Grid test of one candidate. Sizes and positions must agree within 1e-6 px;
// cells are indexed by rounding (x - xmin) / w.
void check_lattice(std::vector<grect<double>>& r, LatticeStats& st)
{
  const size_t m = r.size();
  if (m < 4) return;
  ++st.candidates;
  st.rects += m;
  const double w0 = r[0].width, h0 = r[0].height;
  bool exact = true;
  double sd = 0, xmin = r[0].x, ymin = r[0].y;
  for (const auto& q : r)
  {
    exact = exact && q.width == w0 && q.height == h0;
    sd = std::max(sd, std::max(std::fabs(q.width - w0), std::fabs(q.height - h0)));
    xmin = std::min(xmin, q.x);
    ymin = std::min(ymin, q.y);
  }
  if (exact) st.size_exact_rects += m;
  if (!(w0 > 0 && h0 > 0)) return;
  double pd = 0;
  int64_t nx = 0, ny = 0;
  for (const auto& q : r)
  {
    const double fi = (q.x - xmin) / w0, fj = (q.y - ymin) / h0;
    const int64_t i = std::llround(fi), j = std::llround(fj);
    pd = std::max(pd, std::max(std::fabs(q.x - (xmin + i * w0)), std::fabs(q.y - (ymin + j * h0))));
    nx = std::max(nx, i + 1);
    ny = std::max(ny, j + 1);
  }
  const double tol = 1e-6;
  if (sd > tol || pd > tol) return;
  if (static_cast<uint64_t>(nx * ny) > 4 * m + 16) return;  // too sparse to be an image
  std::vector<uint8_t> seen(static_cast<size_t>(nx * ny), 0);
  for (const auto& q : r)
  {
    const int64_t i = std::llround((q.x - xmin) / w0), j = std::llround((q.y - ymin) / h0);
    uint8_t& s = seen[static_cast<size_t>(j * nx + i)];
    if (s) return;  // overlapping cells
    s = 1;
  }
  st.lattice_rects += m;
  if (static_cast<uint64_t>(nx * ny) == m) st.lattice_full += m;
  st.max_size_dev = std::max(st.max_size_dev, sd);
  st.max_pos_dev = std::max(st.max_pos_dev, pd);
  if (static_cast<uint64_t>(nx * ny) > st.largest_nx * st.largest_ny)
  {
    st.largest_nx = nx;
    st.largest_ny = ny;
    st.fill_frac = static_cast<double>(m) / static_cast<double>(nx * ny);
  }
}

namespace
{
struct Reader
{
  std::FILE* f;
  template <class T>
  T r()
  {
    T v;
    if (std::fread(&v, sizeof(T), 1, f) != 1) throw std::runtime_error("short read");
    return v;
  }
  std::string s()
  {
    const auto n = r<uint32_t>();
    std::string v(n, '\0');
    if (n && std::fread(&v[0], 1, n, f) != n) throw std::runtime_error("short read");
    return v;
  }
  void bytes(void* p, size_t n)
  {
    if (n && std::fread(p, 1, n, f) != n) throw std::runtime_error("short read");
  }
};

// Device font cache entry of a text: identical font descriptions share one.
uint32_t font_of(Source& s, FontDesc&& f)
{
  for (uint32_t i = 0; i < s.fonts.size(); ++i)
  {
    const auto& g = s.fonts[i];
    if (g.weight == f.weight && g.italic == f.italic && g.family == f.family &&
        g.features == f.features && g.generic == f.generic)
      return i;
  }
  s.fonts.push_back(std::move(f));
  return static_cast<uint32_t>(s.fonts.size() - 1);
}
}  // namespace

Source load_dump(const std::string& path)
{
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) throw std::runtime_error("cannot open " + path);
  std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
  Reader rd{f};
  char magic[4];
  rd.bytes(magic, 4);
  if (std::memcmp(magic, "P5D1", 4) != 0) throw std::runtime_error("bad magic");
  Source s;
  s.w = rd.r<double>();
  s.h = rd.r<double>();
  s.fill = rd.r<int32_t>();
  const auto nclip = rd.r<uint32_t>();
  std::vector<grect<double>> clips(nclip);
  for (uint32_t i = 0; i < nclip; ++i)
  {
    const auto id = rd.r<int32_t>();
    clips.at(id) = rd.r<grect<double>>();
  }
  const auto ndc = rd.r<uint64_t>();
  s.ev.reserve(ndc + nclip);
  int32_t last_clip = 0;
  for (uint64_t k = 0; k < ndc; ++k)
  {
    Ev e{};
    e.type = rd.r<uint8_t>();
    const auto clip = rd.r<int32_t>();
    if (clip != last_clip)
    {
      Ev c{};
      c.type = P_CLIP;
      const auto& q = clips.at(clip);
      c.g[0] = q.x, c.g[1] = q.y, c.g[2] = q.width, c.g[3] = q.height;
      s.ev.push_back(c);
      last_clip = clip;
    }
    auto line = [&]
    {
      e.col = rd.r<int32_t>();
      e.lwd = rd.r<double>();
      e.lty = rd.r<int32_t>();
      e.lend = rd.r<int32_t>();
      e.ljoin = rd.r<int32_t>();
      e.lmitre = rd.r<double>();
    };
    auto pts = [&]
    {
      const auto n = rd.r<uint32_t>();
      e.a = static_cast<uint32_t>(s.pts.size());
      e.b = n;
      s.pts.resize(s.pts.size() + n);
      rd.bytes(s.pts.data() + e.a, n * sizeof(gvertex<double>));
    };
    switch (e.type)
    {
      case P_RECT:
        line();
        e.fill = rd.r<int32_t>();
        rd.bytes(e.g, 32);
        break;
      case P_CIRCLE:
        line();
        e.fill = rd.r<int32_t>();
        rd.bytes(e.g, 24);
        break;
      case P_LINE:
        line();
        rd.bytes(e.g, 32);
        break;
      case P_POLYLINE:
        line();
        pts();
        break;
      case P_POLYGON:
        line();
        e.fill = rd.r<int32_t>();
        pts();
        break;
      case P_PATH:
      {
        line();
        e.fill = rd.r<int32_t>();
        e.flag = rd.r<uint8_t>();
        const auto np = rd.r<uint32_t>();
        e.c = static_cast<uint32_t>(s.nper.size());
        e.d = np;
        s.nper.resize(s.nper.size() + np);
        rd.bytes(s.nper.data() + e.c, np * sizeof(int));
        pts();
        break;
      }
      case P_TEXT:
      {
        e.col = rd.r<int32_t>();
        rd.bytes(e.g, 32);  // x y rot hadj
        TextSrc t;
        t.str = rd.s();
        FontDesc fd;
        fd.weight = rd.r<int32_t>();
        fd.features = rd.s();
        fd.family = rd.s();
        t.fontsize = rd.r<double>();
        fd.italic = rd.r<uint8_t>() != 0;
        t.width = rd.r<double>();
        fd.generic = rd.s();
        const auto nfb = rd.r<uint32_t>();
        for (uint32_t i = 0; i < nfb; ++i)
        {
          FallbackRun fr;
          fr.begin = static_cast<uint32_t>(rd.r<uint64_t>());
          fr.end = static_cast<uint32_t>(rd.r<uint64_t>());
          fr.family = rd.s();
          t.fallback.push_back(std::move(fr));
        }
        t.font = font_of(s, std::move(fd));
        e.a = static_cast<uint32_t>(s.texts.size());
        s.texts.push_back(std::move(t));
        break;
      }
      case P_RASTER:
      {
        RasterSrc r;
        r.w = rd.r<int32_t>();
        r.h = rd.r<int32_t>();
        rd.bytes(e.g, 32);
        e.g[4] = rd.r<double>();
        r.interpolate = rd.r<uint8_t>() != 0;
        r.px.resize(static_cast<size_t>(r.w) * r.h);
        rd.bytes(r.px.data(), r.px.size() * 4);
        e.a = static_cast<uint32_t>(s.rasters.size());
        s.rasters.push_back(std::move(r));
        break;
      }
      default:
        throw std::runtime_error("bad record type");
    }
    s.ev.push_back(e);
  }
  std::fclose(f);
  s.nprims = ndc;
  return s;
}

}  // namespace p5
