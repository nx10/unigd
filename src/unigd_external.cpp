#include "unigd_external.h"

#include <atomic>
#include <chrono>
#include <new>

#include "r_thread.h"
#include "renderers.h"
#include "unigd_dev.h"
#include "unigd_version.h"

namespace unigd
{
namespace ex
{
using unigd_handle_t = unigd_handle<unigd::unigd_device>;

unigd_find_results find_results::c_repr()
{
  return {state, static_cast<plot_index_t>(ids.size()), ids.data()};
}

// No C++ exception may cross the C ABI: every entry point catches all
// exceptions and reports failure through its return value.

int api_test_fun()
{
  return 7;
}

void api_log(const char* t_message)
{
  try
  {
    std::string msg(t_message);
    async::r_thread([=]() { Rprintf("unigd client: %s\n", msg.c_str()); });
  }
  catch (...)
  {
  }
}

const char* api_info()
{
  return "unigd " UNIGD_VERSION;
}

UNIGD_CLIENT_ID api_register_client_id()
{
  static std::atomic<UNIGD_CLIENT_ID> client_id_counter{0};
  return client_id_counter++;  // wraps around
}

// R thread only (reads R's device list).
UNIGD_HANDLE api_device_attach(int devnum, unigd_graphics_client* client,
                               UNIGD_CLIENT_ID client_id, void* client_data)
{
  try
  {
    auto dev = unigd_device::from_device_number(devnum);
    if (!dev)
    {
      return nullptr;
    }
    auto handle = std::unique_ptr<unigd_handle_t>(new unigd_handle_t{dev});
    if (dev->attach_client(client, client_id, client_data))
    {
      return handle.release();
    }
  }
  catch (...)
  {
  }
  return nullptr;
}

// R thread only (reads R's device list).
void* api_device_get(int devnum, UNIGD_CLIENT_ID client_id)
{
  try
  {
    auto dev = unigd_device::from_device_number(devnum);
    if (!dev)
    {
      return nullptr;
    }
    graphics_client* client;
    void* client_data;
    if (!dev->get_client(&client, client_id, &client_data))
    {
      return nullptr;
    }

    return client_data;
  }
  catch (...)
  {
  }
  return nullptr;
}

void api_device_destroy(UNIGD_HANDLE handle)
{
  auto* ugd = static_cast<unigd_handle_t*>(handle);
  if (!ugd)
  {
    return;
  }
  // The handle may hold the last reference to the device, whose destructor
  // releases R objects: only do that on the R thread.
  if (async::is_r_thread())
  {
    delete ugd;
    return;
  }
  try
  {
    async::r_thread([ugd]() { delete ugd; });
  }
  catch (...)
  {
    // R thread unreachable: leak rather than touch R from this thread.
  }
}

unigd_device_state api_device_state(UNIGD_HANDLE ugd_handle)
{
  try
  {
    const auto ugd = static_cast<unigd_handle_t*>(ugd_handle);
    return ugd->device->plt_state();
  }
  catch (...)
  {
  }
  return {0, 0, false};
}

// Wait of the entry points without wait_ms. Busy R on Windows still runs
// tasks, but only every so often (measured: ~0.5 s in Sys.sleep(), ~1 s in a
// curl download); short enough for a viewer to fall back to the stored plot
// quickly.
constexpr std::chrono::milliseconds default_r_wait{1500};

UNIGD_CALL_STATUS call_status(bool t_ok, bool t_busy)
{
  return t_busy ? UNIGD_CALL_BUSY : (t_ok ? UNIGD_CALL_OK : UNIGD_CALL_FAILED);
}

UNIGD_CALL_STATUS api_plots_clear_wait(UNIGD_HANDLE ugd_handle, uint32_t wait_ms)
{
  const auto ugd = static_cast<unigd_handle_t*>(ugd_handle);
  bool busy = false;
  const bool ok = ugd->device->api_clear(std::chrono::milliseconds(wait_ms), &busy);
  return call_status(ok, busy);
}

bool api_plots_clear(UNIGD_HANDLE ugd_handle)
{
  const auto ugd = static_cast<unigd_handle_t*>(ugd_handle);
  bool busy = false;
  return ugd->device->api_clear(default_r_wait, &busy);
}

UNIGD_CALL_STATUS api_plots_remove_wait(UNIGD_HANDLE ugd_handle, UNIGD_PLOT_ID id,
                                        uint32_t wait_ms)
{
  const auto ugd = static_cast<unigd_handle_t*>(ugd_handle);
  bool busy = false;
  const bool ok = ugd->device->api_remove(id, std::chrono::milliseconds(wait_ms), &busy);
  return call_status(ok, busy);
}

bool api_plots_remove(UNIGD_HANDLE ugd_handle, UNIGD_PLOT_ID id)
{
  const auto ugd = static_cast<unigd_handle_t*>(ugd_handle);
  bool busy = false;
  return ugd->device->api_remove(id, default_r_wait, &busy);
}

UNIGD_RENDER_HANDLE render_create(UNIGD_HANDLE ugd_handle, UNIGD_RENDERER_ID renderer_id,
                                  UNIGD_PLOT_ID plot_id, unigd_render_args render_args,
                                  unigd_render_access* render_access,
                                  std::chrono::milliseconds wait, bool* busy)
{
  render_access->buffer = nullptr;
  render_access->size = 0;
  try
  {
    const auto ugd = static_cast<unigd_handle_t*>(ugd_handle);
    auto handle =
        ugd->device->api_render(renderer_id, plot_id, render_args.width,
                                render_args.height, render_args.scale, wait, busy);
    if (handle)
    {
      size_t buf_size;
      handle->get_data(&render_access->buffer, &buf_size);
      render_access->size = buf_size;
    }
    return handle.release();
  }
  catch (...)
  {
    render_access->buffer = nullptr;
    render_access->size = 0;
  }
  return nullptr;
}

UNIGD_RENDER_HANDLE api_render_create(UNIGD_HANDLE ugd_handle,
                                      UNIGD_RENDERER_ID renderer_id,
                                      UNIGD_PLOT_ID plot_id,
                                      unigd_render_args render_args,
                                      unigd_render_access* render_access)
{
  bool busy = false;
  return render_create(ugd_handle, renderer_id, plot_id, render_args, render_access,
                       default_r_wait, &busy);
}

UNIGD_RENDER_HANDLE api_render_create_wait(UNIGD_HANDLE ugd_handle,
                                           UNIGD_RENDERER_ID renderer_id,
                                           UNIGD_PLOT_ID plot_id,
                                           unigd_render_args render_args,
                                           unigd_render_access* render_access,
                                           uint32_t wait_ms, UNIGD_CALL_STATUS* status)
{
  bool busy = false;
  auto handle = render_create(ugd_handle, renderer_id, plot_id, render_args,
                              render_access, std::chrono::milliseconds(wait_ms), &busy);
  if (status)
  {
    *status = call_status(handle != nullptr, busy);
  }
  return handle;
}

void api_render_destroy(UNIGD_RENDER_HANDLE handle)
{
  delete static_cast<unigd::ex::render_data*>(handle);
}

UNIGD_FIND_HANDLE api_plots_find(UNIGD_HANDLE ugd_handle, UNIGD_PLOT_RELATIVE offset,
                                 UNIGD_PLOT_INDEX limit, unigd_find_results* results)
{
  try
  {
    const auto ugd = static_cast<unigd_handle_t*>(ugd_handle);

    auto re = std::unique_ptr<find_results>(new find_results{});
    *re = ugd->device->plt_query(offset, limit);
    *results = re->c_repr();
    return re.release();
  }
  catch (...)
  {
  }
  *results = {{0, 0, false}, 0, nullptr};
  return nullptr;
}

void api_plots_find_destroy(UNIGD_FIND_HANDLE handle)
{
  delete static_cast<unigd::ex::find_results*>(handle);
}

UNIGD_RENDERERS_ENTRY_HANDLE api_renderers_find(UNIGD_RENDERER_ID id,
                                                unigd_renderer_info* renderer)
{
  try
  {
    if (!renderers::find_info(id, renderer))
    {
      return nullptr;
    }
  }
  catch (...)
  {
    return nullptr;
  }
  static int ok_return = 1;
  return static_cast<void*>(&ok_return);
}

void api_renderers_find_destroy(UNIGD_RENDERERS_ENTRY_HANDLE handle)
{
  // Placeholder in case a renderer lookup ever needs to alloc (e.g. for dynamic renderer
  // adding/removing)
}

UNIGD_RENDERERS_HANDLE api_renderers(unigd_renderers_list* renderer)
{
  try
  {
    const auto rs = renderers::renderers();

    auto re = std::unique_ptr<std::vector<unigd_renderer_info>>(
        new std::vector<unigd_renderer_info>);

    re->reserve(rs->size());

    for (auto& it : *rs)
    {
      re->emplace_back(it.second.info);
    }

    *renderer = {(*re).data(), re->size()};

    return re.release();
  }
  catch (...)
  {
  }
  *renderer = {nullptr, 0};
  return nullptr;
}

void api_renderers_destroy(UNIGD_RENDERERS_HANDLE handle)
{
  delete static_cast<std::vector<unigd_renderer_info>*>(handle);
}

int api_v1_create(unigd_api_v1** api_)
{
  auto api = new (std::nothrow) unigd_api_v1();
  if (!api)
  {
    *api_ = nullptr;
    return 1;
  }

  api->log = api_log;
  api->info = api_info;

  api->register_client_id = api_register_client_id;

  api->device_attach = api_device_attach;
  api->device_get = api_device_get;
  api->device_destroy = api_device_destroy;

  api->device_state = api_device_state;

  api->device_plots_clear = api_plots_clear;
  api->device_plots_remove = api_plots_remove;

  api->device_render_create = api_render_create;
  api->device_render_destroy = api_render_destroy;

  api->device_plots_find = api_plots_find;
  api->device_plots_find_destroy = api_plots_find_destroy;

  api->renderers = api_renderers;
  api->renderers_destroy = api_renderers_destroy;
  api->renderers_find = api_renderers_find;
  api->renderers_find_destroy = api_renderers_find_destroy;

  api->device_render_create_wait = api_render_create_wait;
  api->device_plots_remove_wait = api_plots_remove_wait;
  api->device_plots_clear_wait = api_plots_clear_wait;

  *api_ = api;
  return 0;
}

int api_v1_destroy(unigd_api_v1* api_)
{
  delete api_;

  return 0;
}

}  // namespace ex
}  // namespace unigd

// There is a bug in cpp11 / decor where pointer types are not detected when the asterisk
// is right-aligned see: https://github.com/r-lib/decor/pull/11
// clang-format off
[[cpp11::init]] void export_api(DllInfo* dll)
// clang-format on
{
  R_RegisterCCallable("unigd", "api_v1_create",
                      reinterpret_cast<DL_FUNC>(unigd::ex::api_v1_create));
  R_RegisterCCallable("unigd", "api_v1_destroy",
                      reinterpret_cast<DL_FUNC>(unigd::ex::api_v1_destroy));
}
