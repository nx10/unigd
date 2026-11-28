// Draw-list study (P5), step 2: replay a captured page into each draw-list
// variant and measure it.
//
// Usage: p5_bench <dump.p5d> <case> <n> <variant> <reps>
//   variant: list (baseline) | batch (SoA batches) | stream (delta stream)
//            | stream_runs (delta stream with run records)
// Prints CSV rows: case,n,variant,rep,metric,value
//
// Heap bytes are counted by replacing the global operator new/delete (usable
// size of every block, so allocator rounding is included, per-block headers
// are not); os_commit_delta is the process commit growth of the build.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>

#ifdef _WIN32
#include <malloc.h>
#define NOGDI  // GDI declares Polyline and Polygon
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#include <malloc.h>
#endif

#include "common.h"
#include "v1_list.h"
#include "v2_batches.h"
#include "v3_stream.h"

namespace p5
{
Source load_dump(const std::string& path);
}

// ---- counting allocator ----------------------------------------------------

static size_t g_live = 0, g_peak = 0, g_nlive = 0;

static inline size_t usable(void* p)
{
#ifdef _WIN32
  return _msize(p);
#else
  return malloc_usable_size(p);
#endif
}

static void* counted_alloc(size_t n)
{
  void* p = std::malloc(n ? n : 1);
  if (!p) throw std::bad_alloc();
  g_live += usable(p);
  ++g_nlive;
  if (g_live > g_peak) g_peak = g_live;
  return p;
}

static void counted_free(void* p) noexcept
{
  if (!p) return;
  g_live -= usable(p);
  --g_nlive;
  std::free(p);
}

void* operator new(size_t n) { return counted_alloc(n); }
void* operator new[](size_t n) { return counted_alloc(n); }
void* operator new(size_t n, const std::nothrow_t&) noexcept
{
  try
  {
    return counted_alloc(n);
  }
  catch (...)
  {
    return nullptr;
  }
}
void* operator new[](size_t n, const std::nothrow_t&) noexcept
{
  try
  {
    return counted_alloc(n);
  }
  catch (...)
  {
    return nullptr;
  }
}
void operator delete(void* p) noexcept { counted_free(p); }
void operator delete[](void* p) noexcept { counted_free(p); }
void operator delete(void* p, size_t) noexcept { counted_free(p); }
void operator delete[](void* p, size_t) noexcept { counted_free(p); }

static double os_commit()
{
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS_EX pmc;
  K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                          sizeof(pmc));
  return static_cast<double>(pmc.PrivateUsage);
#else
  long pages = 0, rss = 0;
  if (std::FILE* f = std::fopen("/proc/self/statm", "r"))
  {
    if (std::fscanf(f, "%ld %ld", &pages, &rss) != 2) rss = 0;
    std::fclose(f);
  }
  return static_cast<double>(rss) * 4096;
#endif
}

// ---- driver ----------------------------------------------------------------

using clk = std::chrono::steady_clock;
static inline double secs(clk::time_point a, clk::time_point b)
{
  return std::chrono::duration<double>(b - a).count();
}

static std::string g_case, g_n, g_variant;
static int g_rep = 0;
static void out(const char* metric, double v)
{
  std::printf("%s,%s,%s,%d,%s,%.9g\n", g_case.c_str(), g_n.c_str(), g_variant.c_str(), g_rep,
              metric, v);
}

namespace p5
{
inline size_t units(const unigd::renderers::Page& p) { return p.dcs.size(); }
inline size_t units(const v2::Page& p)
{
  size_t n = p.open.b.size();
  for (const auto& s : p.sealed) n += s->b.size();
  return n;
}
inline size_t units(const v3::Page& p) { return p.sealed.size() + (p.tail ? 1 : 0); }

using V1Page = unigd::renderers::Page;
inline double visit_noop(const V1Page& p) { return v1::visit_noop(p); }
inline double visit_noop(const v2::Page& p) { return v2::visit_noop(p); }
inline double visit_noop(const v3::Page& p) { return v3::visit_noop(p); }
inline Acc visit_full(const V1Page& p) { return v1::visit_full(p); }
inline Acc visit_full(const v2::Page& p) { return v2::visit_full(p); }
inline Acc visit_full(const v3::Page& p) { return v3::visit_full(p); }
inline RunStats runs(const V1Page& p) { return v1::runs(p); }
inline RunStats runs(const v2::Page& p) { return v2::runs(p); }
inline RunStats runs(const v3::Page& p) { return v3::runs(p); }
inline LatticeStats lattice(const V1Page& p) { return v1::lattice(p); }
inline LatticeStats lattice(const v2::Page& p) { return v2::lattice(p); }
inline LatticeStats lattice(const v3::Page& p) { return v3::lattice(p); }
inline V1Page deep_clone(const V1Page& p) { return p.clone(); }
inline v2::Page deep_clone(const v2::Page& p) { return p.deep_clone(); }
inline v3::Page deep_clone(const v3::Page& p) { return p.deep_clone(); }
}  // namespace p5

template <class Builder>
static void run(const p5::Source& src, int reps, bool has_deep)
{
  for (g_rep = 1; g_rep <= reps; ++g_rep)
  {
    const size_t live0 = g_live, n0 = g_nlive;
    const double commit0 = os_commit();
    g_peak = g_live;
    auto t0 = clk::now();
    auto* b = new Builder(src);
    for (const auto& e : src.ev) b->append(src, e);
    b->flush();
    auto t1 = clk::now();
    const auto& page = b->page;
    out("append_s", secs(t0, t1));
    out("live_bytes", static_cast<double>(g_live - live0));
    out("peak_bytes", static_cast<double>(g_peak - live0));
    out("live_allocs", static_cast<double>(g_nlive - n0));
    out("os_commit_delta", os_commit() - commit0);
    out("units", static_cast<double>(p5::units(page)));

    {
      auto a = clk::now();
      const double acc = p5::visit_noop(page);
      auto z = clk::now();
      out("visit_noop_s", secs(a, z));
      out("noop_checksum", acc);
    }
    {
      auto a = clk::now();
      const p5::Acc acc = p5::visit_full(page);
      auto z = clk::now();
      out("visit_full_s", secs(a, z));
      out("full_checksum_lo", static_cast<double>(acc.h & 0xFFFFFFFFu));
      out("full_prims", static_cast<double>(acc.n));
    }
    {
      auto a = clk::now();
      const p5::RunStats st = p5::runs(page);
      auto z = clk::now();
      out("runs_s", secs(a, z));
      out("runs", static_cast<double>(st.runs));
      out("runs_prims", static_cast<double>(st.prims));
      out("runs_longest", static_cast<double>(st.longest));
      out("runs_prims_ge64", static_cast<double>(st.prims_in_runs_ge64));
    }
    {
      auto a = clk::now();
      const p5::LatticeStats st = p5::lattice(page);
      auto z = clk::now();
      out("lattice_s", secs(a, z));
      out("lattice_candidates", static_cast<double>(st.candidates));
      out("lattice_cand_rects", static_cast<double>(st.rects));
      out("lattice_rects", static_cast<double>(st.lattice_rects));
      out("lattice_full_rects", static_cast<double>(st.lattice_full));
      out("lattice_size_exact_rects", static_cast<double>(st.size_exact_rects));
      out("lattice_nx", static_cast<double>(st.largest_nx));
      out("lattice_ny", static_cast<double>(st.largest_ny));
      out("lattice_fill_frac", st.fill_frac);
      out("lattice_max_size_dev", st.max_size_dev);
      out("lattice_max_pos_dev", st.max_pos_dev);
    }
    {
      const size_t l = g_live, n = g_nlive;
      auto a = clk::now();
      auto* c = new auto(page.clone());
      auto z = clk::now();
      out("cow_clone_s", secs(a, z));
      out("cow_clone_bytes", static_cast<double>(g_live - l));
      out("cow_clone_allocs", static_cast<double>(g_nlive - n));
      a = clk::now();
      delete c;
      z = clk::now();
      out("cow_clone_destroy_s", secs(a, z));
    }
    if (has_deep)
    {
      const size_t l = g_live;
      auto a = clk::now();
      auto* c = new auto(p5::deep_clone(page));
      auto z = clk::now();
      out("deep_clone_s", secs(a, z));
      out("deep_clone_bytes", static_cast<double>(g_live - l));
      delete c;
    }
    {
      auto a = clk::now();
      delete b;
      auto z = clk::now();
      out("destroy_s", secs(a, z));
    }
    std::fflush(stdout);
  }
}

int main(int argc, char** argv)
{
  if (argc != 6)
  {
    std::fprintf(stderr, "usage: p5_bench <dump> <case> <n> <variant> <reps>\n");
    return 2;
  }
  g_case = argv[2];
  g_n = argv[3];
  g_variant = argv[4];
  const int reps = std::atoi(argv[5]);
  const p5::Source src = p5::load_dump(argv[1]);
  g_rep = 0;
  out("prims", static_cast<double>(src.nprims));
  out("events", static_cast<double>(src.ev.size()));
  if (g_variant == "list")
    run<p5::v1::Builder>(src, reps, false);
  else if (g_variant == "batch")
    run<p5::v2::Builder>(src, reps, true);
  else if (g_variant == "stream")
    run<p5::v3::Builder<false>>(src, reps, true);
  else if (g_variant == "stream_runs")
    run<p5::v3::Builder<true>>(src, reps, true);
  else
  {
    std::fprintf(stderr, "unknown variant\n");
    return 2;
  }
  return 0;
}
