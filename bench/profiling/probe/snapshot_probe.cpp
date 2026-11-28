// Copy-on-write snapshot probe: times Page::clone() of the newest page, the
// copy page_store::m_write() makes when a render holds the page that R draws
// on. Uses only what every draw list layout has (clone(), dcs.size()), so
// the same file builds against older versions for before/after numbers.
//
// Built into a scratch copy of the package with
//   Rscript bench/profiling/probe/build_probe.R <pkg> <build> <lib> snapshot_probe.cpp
// and run by snapshot_run.R.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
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
#include <fmt/format.h>

#define private public
#define protected public
#include "page_store.h"
#include "unigd_dev.h"
#undef private
#undef protected

using namespace unigd;
using clk = std::chrono::steady_clock;

namespace
{
std::vector<renderers::Page> held;

std::shared_ptr<renderers::Page> newest_page(int devnum)
{
  auto dev = unigd_device::from_device_number(devnum);
  if (!dev)
  {
    cpp11::stop("not a unigd device");
  }
  auto& pages = dev->m_data_store->m_pages;
  if (pages.empty())
  {
    cpp11::stop("no pages");
  }
  return pages.back();
}
}  // namespace

// Median and minimum seconds of t_reps clones, and the draw call count.
[[cpp11::register]] cpp11::writable::doubles perf_snapshot_(int devnum, int reps)
{
  auto page = newest_page(devnum);
  std::vector<double> t;
  for (int i = 0; i < reps; ++i)
  {
    const auto t0 = clk::now();
    renderers::Page copy = page->clone();
    const auto t1 = clk::now();
    t.push_back(std::chrono::duration<double>(t1 - t0).count());
  }
  std::sort(t.begin(), t.end());
  using namespace cpp11::literals;
  return {"draw_calls"_nm = static_cast<double>(page->dcs.size()),
          "median_s"_nm = t[t.size() / 2], "min_s"_nm = t.front()};
}

// Keeps t_k clones alive (for a memory delta measured from R).
[[cpp11::register]] double perf_snapshot_hold_(int devnum, int k)
{
  auto page = newest_page(devnum);
  const auto t0 = clk::now();
  for (int i = 0; i < k; ++i)
  {
    held.push_back(page->clone());
  }
  return std::chrono::duration<double>(clk::now() - t0).count();
}

[[cpp11::register]] double perf_snapshot_release_()
{
  const auto t0 = clk::now();
  held.clear();
  held.shrink_to_fit();
  return std::chrono::duration<double>(clk::now() - t0).count();
}
