// Internal helpers for testing C API behaviour that needs a second thread.

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include <cpp11/doubles.hpp>
#include <cpp11/function.hpp>
#include <cpp11/integers.hpp>
#include <cpp11/list.hpp>
#define R_NO_REMAP
#include <R_ext/GraphicsEngine.h>
#include <unigd_api.h>

#include "marker_stamp.h"
#include "r_thread.h"
#include "renderer_cairo.h"
#include "unigd_dev.h"

namespace
{
int state_changes = 0;
unigd_graphics_client test_client{[](void*) {}, [](void*) {},
                                  [](void*) { state_changes++; },
                                  [](void*) -> const char* { return "unigd test"; }};

struct pending_call
{
  std::mutex mutex;
  std::condition_variable cv;
  bool started{false};
  bool finished{false};
  bool rendered{false};
  int status{-1};  // UNIGD_CALL_* of the *_wait entry points, else -1
  double seconds{0};
  std::string output;  // render result
};
}  // namespace

// Calls the C API from another thread to render the newest plot of device
// `devnum` at a new size, which needs the R thread. While that call waits,
// closes the device without processing R events, then reports how the call
// ended and how C API calls behave on the closed device.
[[cpp11::register]] cpp11::list unigd_test_close_while_pending_(int devnum)
{
  using namespace cpp11::literals;
  using clock = std::chrono::steady_clock;

  // Same entry points as a LinkingTo client.
  unigd_api_v1* api = nullptr;
  if (unigd_api_v1_create(&api) != 0 || !api)
  {
    cpp11::stop("Could not create API");
  }
  UNIGD_HANDLE handle =
      api->device_attach(devnum, &test_client, api->register_client_id(), nullptr);
  if (!handle)
  {
    unigd_api_v1_destroy(api);
    cpp11::stop("Could not attach to device");
  }

  auto call = std::make_shared<pending_call>();
  std::thread worker(
      [api, handle, call]()
      {
        {
          const std::lock_guard<std::mutex> lock(call->mutex);
          call->started = true;
        }
        call->cv.notify_all();
        unigd_render_access access;
        auto render = api->device_render_create(
            handle, "svg", static_cast<UNIGD_PLOT_ID>(-1), {321, 123, 1}, &access);
        const bool rendered = render != nullptr && access.size > 0;
        api->device_render_destroy(render);
        {
          const std::lock_guard<std::mutex> lock(call->mutex);
          call->finished = true;
          call->rendered = rendered;
        }
        call->cv.notify_all();
      });

  bool finished = false;
  bool rendered = false;
  double seconds = -1;
  {
    std::unique_lock<std::mutex> lock(call->mutex);
    call->cv.wait(lock, [&] { return call->started; });
  }
  // Give the worker time to queue its task and start waiting.
  std::this_thread::sleep_for(std::chrono::milliseconds(200));

  const auto t0 = clock::now();
  GEkillDevice(GEgetDevice(devnum - 1));  // dev.off(devnum)
  {
    std::unique_lock<std::mutex> lock(call->mutex);
    finished =
        call->cv.wait_for(lock, std::chrono::seconds(5), [&] { return call->finished; });
    rendered = call->rendered;
  }
  seconds = std::chrono::duration<double>(clock::now() - t0).count();

  if (!finished)
  {
    // Still blocked: leak rather than free what the worker uses.
    worker.detach();
    return cpp11::writable::list(
        {"finished"_nm = false, "rendered"_nm = false, "seconds"_nm = seconds});
  }
  worker.join();

  // The handle still references the closed device: calls must fail at once.
  unigd_render_access access;
  auto render = api->device_render_create(handle, "svg", static_cast<UNIGD_PLOT_ID>(-1),
                                          {300, 100, 1}, &access);
  const bool after_render = render != nullptr;
  api->device_render_destroy(render);
  const bool after_remove =
      api->device_plots_remove(handle, static_cast<UNIGD_PLOT_ID>(-1));
  const bool after_clear = api->device_plots_clear(handle);

  api->device_destroy(handle);
  unigd_api_v1_destroy(api);

  return cpp11::writable::list({"finished"_nm = finished, "rendered"_nm = rendered,
                                "seconds"_nm = seconds, "after_render"_nm = after_render,
                                "after_remove"_nm = after_remove,
                                "after_clear"_nm = after_clear});
}

namespace
{
// One background C API call at a time (unigd_test_call_*).
struct background_call
{
  unigd_api_v1* api{nullptr};
  UNIGD_HANDLE handle{nullptr};
  std::thread worker;
  std::shared_ptr<pending_call> state;
};

background_call current_call;

bool call_finished(const std::shared_ptr<pending_call>& t_state)
{
  const std::lock_guard<std::mutex> lock(t_state->mutex);
  return t_state->finished;
}

void start_call(int devnum, const std::string& op, double width, double height,
                int wait_ms)
{
  if (current_call.state)
  {
    cpp11::stop("A call is already running");
  }
  unigd_api_v1* api = nullptr;
  if (unigd_api_v1_create(&api) != 0 || !api)
  {
    cpp11::stop("Could not create API");
  }
  UNIGD_HANDLE handle =
      api->device_attach(devnum, &test_client, api->register_client_id(), nullptr);
  if (!handle)
  {
    unigd_api_v1_destroy(api);
    cpp11::stop("Could not attach to device");
  }
  auto state = std::make_shared<pending_call>();
  current_call.api = api;
  current_call.handle = handle;
  current_call.state = state;
  current_call.worker = std::thread(
      [api, handle, state, op, width, height, wait_ms]()
      {
        const auto t0 = std::chrono::steady_clock::now();
        bool ok = false;
        int status = -1;
        std::string output;
        const auto newest = static_cast<UNIGD_PLOT_ID>(-1);
        const auto wait = static_cast<uint32_t>(wait_ms);
        if (op == "render" || op == "render_first")
        {
          // render_first: the first plot instead of the newest.
          UNIGD_PLOT_ID id = newest;
          if (op == "render_first")
          {
            unigd_find_results found;
            auto find = api->device_plots_find(handle, 0, 1, &found);
            if (found.size > 0)
            {
              id = found.ids[0];
            }
            api->device_plots_find_destroy(find);
          }
          unigd_render_access access;
          auto render = wait_ms < 0 ? api->device_render_create(
                                          handle, "svg", id, {width, height, 1}, &access)
                                    : api->device_render_create_wait(
                                          handle, "svg", id, {width, height, 1}, &access,
                                          wait, &status);
          ok = render != nullptr && access.size > 0;
          if (ok)
          {
            output.assign(access.buffer, access.buffer + access.size);
          }
          api->device_render_destroy(render);
        }
        else if (op == "remove")
        {
          if (wait_ms < 0)
          {
            ok = api->device_plots_remove(handle, newest);
          }
          else
          {
            status = api->device_plots_remove_wait(handle, newest, wait);
            ok = status == UNIGD_CALL_OK;
          }
        }
        else if (op == "clear")
        {
          if (wait_ms < 0)
          {
            ok = api->device_plots_clear(handle);
          }
          else
          {
            status = api->device_plots_clear_wait(handle, wait);
            ok = status == UNIGD_CALL_OK;
          }
        }
        {
          const std::lock_guard<std::mutex> lock(state->mutex);
          state->finished = true;
          state->rendered = ok;
          state->status = status;
          state->seconds =
              std::chrono::duration<double>(std::chrono::steady_clock::now() - t0)
                  .count();
          state->output = std::move(output);
        }
        state->cv.notify_all();
      });
}
}  // namespace

// Starts `op` ("render" at width x height, "render_first" for the first plot,
// "remove" or "clear" of the newest plot) on device `devnum` from another
// thread.
[[cpp11::register]] void unigd_test_call_start_(int devnum, std::string op, double width,
                                                double height)
{
  start_call(devnum, op, width, height, -1);
}

// Like unigd_test_call_start_(), with the *_wait entry points. Then blocks R's
// main thread without processing events (like a long computation in C) for up
// to `block_ms` or until the call has finished.
[[cpp11::register]] cpp11::list unigd_test_call_start_wait_(int devnum, std::string op,
                                                            double width, double height,
                                                            int wait_ms, int block_ms)
{
  using namespace cpp11::literals;
  start_call(devnum, op, width, height, wait_ms);
  const auto t0 = std::chrono::steady_clock::now();
  bool finished;
  {
    const auto state = current_call.state;
    std::unique_lock<std::mutex> lock(state->mutex);
    finished = state->cv.wait_for(lock, std::chrono::milliseconds(block_ms),
                                  [&] { return state->finished; });
  }
  const double seconds =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return cpp11::writable::list({"finished"_nm = finished, "seconds"_nm = seconds,
                                "state_changes"_nm = state_changes});
}

// Runs queued R thread tasks for up to `ms` milliseconds or until the call
// started by unigd_test_call_start_() has finished. Returns whether it has.
[[cpp11::register]] bool unigd_test_call_poll_(double ms)
{
  if (!current_call.state)
  {
    cpp11::stop("No call running");
  }
  const auto end = std::chrono::steady_clock::now() +
                   std::chrono::milliseconds(static_cast<long long>(ms));
  for (;;)
  {
    unigd::async::run_queued_tasks();
    if (call_finished(current_call.state))
    {
      return true;
    }
    if (std::chrono::steady_clock::now() >= end)
    {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

// Waits (running queued tasks) for the call to finish, then cleans up.
[[cpp11::register]] cpp11::list unigd_test_call_finish_()
{
  using namespace cpp11::literals;
  if (!current_call.state)
  {
    return cpp11::writable::list({"finished"_nm = false, "ok"_nm = false});
  }
  const bool finished = unigd_test_call_poll_(5000);
  bool ok = false;
  std::string status = "none";
  double seconds = NA_REAL;
  std::string output;
  if (finished)
  {
    current_call.worker.join();
    const auto& state = *current_call.state;
    ok = state.rendered;
    status = state.status == UNIGD_CALL_OK       ? "ok"
             : state.status == UNIGD_CALL_FAILED ? "failed"
             : state.status == UNIGD_CALL_BUSY   ? "busy"
                                                 : "none";
    seconds = state.seconds;
    output = state.output;
    current_call.api->device_destroy(current_call.handle);
    unigd_api_v1_destroy(current_call.api);
  }
  else
  {
    // Still blocked: leak rather than free what the worker uses.
    current_call.worker.detach();
  }
  current_call = background_call();
  return cpp11::writable::list({"finished"_nm = finished, "ok"_nm = ok,
                                "status"_nm = status, "seconds"_nm = seconds,
                                "output"_nm = output});
}

namespace
{
// A client that renders the newest plot from its state_change callback.
struct callback_client_state
{
  unigd_api_v1* api{nullptr};
  UNIGD_HANDLE handle{nullptr};
  int devnum{0};
  UNIGD_CLIENT_ID client_id{0};
  double width{0};
  double height{0};
  int calls{0};
  int rendered{0};
};

callback_client_state callback_state;
unigd_graphics_client callback_client{
    [](void*) {}, [](void*) {},
    [](void* t_data)
    {
      auto* state = static_cast<callback_client_state*>(t_data);
      if (!state->handle)
      {
        return;
      }
      state->calls++;
      if (state->width <= 0)
      {
        return;
      }
      unigd_render_access access;
      auto render = state->api->device_render_create(
          state->handle, "svg", static_cast<UNIGD_PLOT_ID>(-1),
          {state->width, state->height, 1}, &access);
      if (render != nullptr && access.size > 0)
      {
        state->rendered++;
      }
      state->api->device_render_destroy(render);
    },
    [](void*) -> const char* { return "unigd test callback"; }};
}  // namespace

cpp11::list unigd_test_callback_detach_();

// Attaches a client to device `devnum` that counts state_change callbacks and,
// with a width, renders the newest plot at width x height from each (on R's
// main thread, as the C API allows).
[[cpp11::register]] void unigd_test_callback_attach_(int devnum, double width,
                                                     double height)
{
  unigd_test_callback_detach_();
  unigd_api_v1* api = nullptr;
  if (unigd_api_v1_create(&api) != 0 || !api)
  {
    cpp11::stop("Could not create API");
  }
  callback_state.api = api;
  callback_state.width = width;
  callback_state.height = height;
  callback_state.devnum = devnum;
  callback_state.client_id = api->register_client_id();
  callback_state.handle = api->device_attach(devnum, &callback_client,
                                             callback_state.client_id, &callback_state);
  if (!callback_state.handle)
  {
    unigd_api_v1_destroy(api);
    callback_state = callback_client_state();
    cpp11::stop("Could not attach to device");
  }
}

// Detaches the callback client and reports its callbacks and successful
// renders.
[[cpp11::register]] cpp11::list unigd_test_callback_detach_()
{
  using namespace cpp11::literals;
  const int calls = callback_state.calls;
  const int rendered = callback_state.rendered;
  if (callback_state.handle)
  {
    // Detach the client, so the device has none again.
    const auto dev = unigd::unigd_device::from_device_number(callback_state.devnum);
    unigd::ex::graphics_client* client = nullptr;
    void* data = nullptr;
    if (dev && dev->get_client(&client, callback_state.client_id, &data))
    {
      dev->remove_client();
    }
    callback_state.api->device_destroy(callback_state.handle);
    unigd_api_v1_destroy(callback_state.api);
  }
  callback_state = callback_client_state();
  return cpp11::writable::list({"calls"_nm = calls, "rendered"_nm = rendered});
}

// Number of state_change callbacks received by test clients.
[[cpp11::register]] int unigd_test_state_changes_()
{
  return state_changes;
}

namespace
{
// Counts its run and queues the next one, `left` in all.
struct chain_task
{
  std::shared_ptr<int> count;
  int left;

  void operator()()
  {
    ++*count;
    if (left > 1)
    {
      unigd::async::r_thread(chain_task{count, left - 1});
    }
  }
};
}  // namespace

// Queues a task that queues the next one (`n` in all), then runs the queued
// tasks `n` times. Returns how many of them had run after each time: tasks
// queued by a running task wait for the next time.
[[cpp11::register]] cpp11::integers unigd_test_task_batches_(int n)
{
  cpp11::writable::integers runs;
  if (n <= 0)
  {
    return runs;
  }
  auto count = std::make_shared<int>(0);
  unigd::async::r_thread(chain_task{count, n});
  for (int i = 0; i < n; ++i)
  {
    unigd::async::run_queued_tasks();
    runs.push_back(*count);
  }
  return runs;
}

// unigd_api_v1_revision() as a LinkingTo client sees it.
[[cpp11::register]] int unigd_test_api_revision_()
{
  unigd_api_v1* api = nullptr;
  if (unigd_api_v1_create(&api) != 0 || !api)
  {
    cpp11::stop("Could not create API");
  }
  const int rev = unigd_api_v1_revision(api);
  unigd_api_v1_destroy(api);
  return rev;
}

namespace
{
std::string fake_info;
}

// unigd_api_v1_revision() for a unigd whose info() reports `info`.
[[cpp11::register]] int unigd_test_api_revision_of_(std::string info)
{
  fake_info = info;
  unigd_api_v1 api{};
  api.info = []() -> const char*
  {
    return fake_info.c_str();
  };
  return unigd_api_v1_revision(&api);
}

// device_plot_stats() of plot `id` (-1: the newest) of device `devnum`, as a
// LinkingTo client calls it, with `size` as the struct size the client knows
// (0: its sizeof). NULL if the call fails.
[[cpp11::register]] SEXP unigd_test_plot_stats_(int devnum, double id, double size)
{
  using namespace cpp11::literals;
  unigd_api_v1* api = nullptr;
  if (unigd_api_v1_create(&api) != 0 || !api)
  {
    cpp11::stop("Could not create API");
  }
  UNIGD_HANDLE handle =
      api->device_attach(devnum, &test_client, api->register_client_id(), nullptr);
  if (!handle)
  {
    unigd_api_v1_destroy(api);
    cpp11::stop("Could not attach");
  }
  unigd_plot_stats st;
  std::memset(&st, 0xFF, sizeof(st));
  st.size = size > 0 ? static_cast<uint64_t>(size) : sizeof(st);
  const bool ok = api->device_plot_stats(
      handle, id < 0 ? static_cast<UNIGD_PLOT_ID>(-1) : static_cast<UNIGD_PLOT_ID>(id),
      &st);
  // Detach, so the device has no client again.
  if (const auto dev = unigd::unigd_device::from_device_number(devnum))
  {
    dev->remove_client();
  }
  api->device_destroy(handle);
  unigd_api_v1_destroy(api);
  if (!ok)
  {
    return R_NilValue;
  }
  // Members past the filled size keep the 0xFF bytes: -1 as a double here.
  const auto n = [](uint64_t v)
  {
    return static_cast<double>(static_cast<int64_t>(v));
  };
  return cpp11::writable::list(
      {"size"_nm = n(st.size), "width"_nm = st.width, "height"_nm = st.height,
       "draw_calls"_nm = n(st.draw_calls), "markers"_nm = n(st.markers),
       "rects"_nm = n(st.rects), "segments"_nm = n(st.segments), "paths"_nm = n(st.paths),
       "vertices"_nm = n(st.vertices), "texts"_nm = n(st.texts),
       "text_bytes"_nm = n(st.text_bytes), "glyph_runs"_nm = n(st.glyph_runs),
       "glyphs"_nm = n(st.glyphs), "glyph_points"_nm = n(st.glyph_points),
       "rasters"_nm = n(st.rasters), "raster_pixels"_nm = n(st.raster_pixels),
       "group_uses"_nm = n(st.group_uses)});
}

// Calls the releasePattern callback of device `devnum` (R has no R level
// function for it; grid only releases all patterns).
[[cpp11::register]] void unigd_test_release_pattern_(int devnum, SEXP ref)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  gdd->dev->releasePattern(ref, gdd->dev);
}

// Calls the releaseClipPath callback of device `devnum` (R has no R level
// function for it; grid only releases all clipping paths).
[[cpp11::register]] void unigd_test_release_clip_path_(int devnum, SEXP ref)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  gdd->dev->releaseClipPath(ref, gdd->dev);
}

// Calls the setClipPath callback of device `devnum` directly, past the
// graphics engine's check for a path being recorded.
[[cpp11::register]] SEXP unigd_test_set_clip_path_(int devnum, SEXP path, SEXP ref)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  return gdd->dev->setClipPath(path, ref, gdd->dev);
}

// Calls the releaseMask callback of device `devnum` (R has no R level
// function for it; grid only releases all masks).
[[cpp11::register]] void unigd_test_release_mask_(int devnum, SEXP ref)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  gdd->dev->releaseMask(ref, gdd->dev);
}

// Calls the setMask callback of device `devnum` directly, past the graphics
// engine's check for a path being recorded.
[[cpp11::register]] SEXP unigd_test_set_mask_(int devnum, SEXP mask, SEXP ref)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  return gdd->dev->setMask(mask, ref, gdd->dev);
}

// Calls the releaseGroup callback of device `devnum` (R has no R level
// function for it; grid only releases all groups).
[[cpp11::register]] void unigd_test_release_group_(int devnum, SEXP ref)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  gdd->dev->releaseGroup(ref, gdd->dev);
}

// Calls the defineGroup callback of device `devnum` directly, past the
// graphics engine's check for a path being recorded.
[[cpp11::register]] SEXP unigd_test_define_group_(int devnum, SEXP source, int op,
                                                  SEXP destination)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  return gdd->dev->defineGroup(source, op, destination, gdd->dev);
}

// Calls the stroke callback of device `devnum` directly (with the current
// graphics context of grid's default gpar), past the graphics engine's check
// for a path being recorded.
[[cpp11::register]] void unigd_test_stroke_(int devnum, SEXP path)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  R_GE_gcontext gc{};
  gc.col = R_RGB(0, 0, 0);
  gc.fill = R_TRANWHITE;
  gc.lwd = 1;
  gc.lty = 0;
  gc.lend = GE_ROUND_CAP;
  gc.ljoin = GE_ROUND_JOIN;
  gc.lmitre = 10;
  gc.patternFill = R_NilValue;
  gdd->dev->stroke(path, &gc, gdd->dev);
}

// Calls the setPattern callback of device `devnum` directly, past the
// graphics engine, which ignores patterns while a path is recorded.
[[cpp11::register]] SEXP unigd_test_set_pattern_(int devnum, SEXP pattern)
{
  const pGEDevDesc gdd = GEgetDevice(devnum - 1);
  if (gdd == nullptr || gdd->dev == nullptr)
  {
    cpp11::stop("No such device");
  }
  return gdd->dev->setPattern(pattern, gdd->dev);
}

// The box Cairo bounds a glyph run of size 10 by: one glyph at (100, 200)
// with an unknown (null), empty, or one point outline.
[[cpp11::register]] cpp11::doubles unigd_test_glyph_run_box_(std::string outline)
{
#ifdef UNIGD_NO_CAIRO
  return cpp11::writable::doubles();
#else
  unigd::renderers::GlyphOutline o;
  if (outline == "point")
  {
    o.ops = {unigd::renderers::GlyphOutline::MOVE};
    o.points = {{0.3, 0.4}};
    o.radius = 0.5;
  }
  unigd::renderers::GlyphRun run;
  run.size = 10;
  run.glyphs.push_back({1, {100, 200}, outline == "null" ? nullptr : &o});
  double b[4];
  unigd::renderers::glyph_run_box(run, b);
  return cpp11::writable::doubles({b[0], b[1], b[2], b[3]});
#endif
}

// Cairo draws glyph runs from their font files (cairo-ft).
[[cpp11::register]] bool unigd_test_cairo_ft_glyphs_()
{
#ifdef UNIGD_NO_CAIRO
  return false;
#else
  return unigd::renderers::cairo_ft_glyphs();
#endif
}

// Turns marker stamping in the Cairo image renderers on or off, returns the
// previous setting (false without Cairo).
[[cpp11::register]] bool unigd_test_marker_stamping_(bool on)
{
#ifndef UNIGD_NO_CAIRO
  return unigd::renderers::set_marker_stamping(on);
#else
  return false;
#endif
}
