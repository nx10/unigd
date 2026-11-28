// Draw list memory and copy-on-write snapshot probe.
//
// Replaces the global operator new and delete of the package library to
// count the bytes its allocations hold (usable size), so the memory of a page
// and of a snapshot is exact instead of a process memory delta. Times
// Page::clone(), the copy page_store::m_write() makes when a render holds the
// page that R draws on. Uses only what every draw list layout has (clone(),
// dcs.size()), so the same file builds against older versions for
// before/after numbers.
//
// Built into a scratch copy of the package with
//   Rscript bench/profiling/probe/build_probe.R <pkg> <build> <lib> snapshot_probe.cpp
// and run by snapshot_run.R.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <new>
#include <shared_mutex>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <malloc.h>
#define PROBE_USABLE_SIZE _msize
#elif defined(__APPLE__)
#include <malloc/malloc.h>
#define PROBE_USABLE_SIZE malloc_size
#else
#include <malloc.h>
#define PROBE_USABLE_SIZE malloc_usable_size
#endif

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

namespace
{
std::atomic<long long> heap_live{0};

void* counted_new(std::size_t t_size)
{
  void* p = std::malloc(t_size == 0 ? 1 : t_size);
  if (p == nullptr)
  {
    throw std::bad_alloc();
  }
  heap_live += static_cast<long long>(PROBE_USABLE_SIZE(p));
  return p;
}

void counted_delete(void* t_p) noexcept
{
  if (t_p != nullptr)
  {
    heap_live -= static_cast<long long>(PROBE_USABLE_SIZE(t_p));
    std::free(t_p);
  }
}
}  // namespace

void* operator new(std::size_t t_size)
{
  return counted_new(t_size);
}

void* operator new[](std::size_t t_size)
{
  return counted_new(t_size);
}

void* operator new(std::size_t t_size, const std::nothrow_t&) noexcept
{
  try
  {
    return counted_new(t_size);
  }
  catch (...)
  {
    return nullptr;
  }
}

void* operator new[](std::size_t t_size, const std::nothrow_t&) noexcept
{
  try
  {
    return counted_new(t_size);
  }
  catch (...)
  {
    return nullptr;
  }
}

void operator delete(void* t_p) noexcept
{
  counted_delete(t_p);
}

void operator delete[](void* t_p) noexcept
{
  counted_delete(t_p);
}

void operator delete(void* t_p, std::size_t) noexcept
{
  counted_delete(t_p);
}

void operator delete[](void* t_p, std::size_t) noexcept
{
  counted_delete(t_p);
}

void operator delete(void* t_p, const std::nothrow_t&) noexcept
{
  counted_delete(t_p);
}

void operator delete[](void* t_p, const std::nothrow_t&) noexcept
{
  counted_delete(t_p);
}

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

// Bytes that allocations of the package library hold now.
[[cpp11::register]] double perf_heap_bytes_()
{
  return static_cast<double>(heap_live.load());
}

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

// Keeps t_k clones alive, returns the bytes they hold.
[[cpp11::register]] double perf_snapshot_hold_(int devnum, int k)
{
  auto page = newest_page(devnum);
  held.reserve(held.size() + static_cast<std::size_t>(k));
  const long long b0 = heap_live.load();
  for (int i = 0; i < k; ++i)
  {
    held.push_back(page->clone());
  }
  return static_cast<double>(heap_live.load() - b0);
}

[[cpp11::register]] double perf_snapshot_release_()
{
  const auto t0 = clk::now();
  held.clear();
  held.shrink_to_fit();
  return std::chrono::duration<double>(clk::now() - t0).count();
}
