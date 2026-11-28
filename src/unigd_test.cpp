// Internal helpers for testing C API behaviour that needs a second thread.

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

#include <cpp11/function.hpp>
#include <cpp11/list.hpp>
#define R_NO_REMAP
#include <R_ext/GraphicsEngine.h>
#include <unigd_api.h>

namespace
{
unigd_graphics_client test_client{[](void*) {}, [](void*) {}, [](void*) {},
                                  [](void*) -> const char* { return "unigd test"; }};

struct pending_call
{
  std::mutex mutex;
  std::condition_variable cv;
  bool started{false};
  bool finished{false};
  bool rendered{false};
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
