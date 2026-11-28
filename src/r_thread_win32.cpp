#ifdef _WIN32
#include "r_thread.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <windows.h>

#include <cpp11/R.hpp>
#include <cpp11/protect.hpp>

namespace unigd
{
namespace async
{
namespace
{
const UINT UNIGD_MESSAGE_ID = WM_USER + 217;
threadsafe_queue<function_wrapper> work_queue;
// Guards ipc_initialized and the message window, so no task is queued or
// notified while ipc_close() runs.
std::mutex ipc_mutex;
bool ipc_initialized{false};
HWND message_hwind{nullptr};
std::string window_class_name;
std::thread::id r_thread_id;

inline void r_print_error(const char* message)
{
  REprintf("Error (unigd IPC): %s\n", message);
}

inline void process_tasks()
{
  function_wrapper task;
  while (work_queue.try_pop(task))
  {
    task.call();
  }
}

LRESULT CALLBACK window_callback(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case UNIGD_MESSAGE_ID:
      process_tasks();
      return 0;
    default:
      return DefWindowProc(hWnd, message, wParam, lParam);
  }
}

// The module (DLL) that contains this code.
inline HINSTANCE this_module()
{
  HMODULE module = nullptr;
  GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                         GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                     reinterpret_cast<LPCSTR>(&window_callback), &module);
  return module;
}

// A window class stores its window procedure. Each loaded DLL instance (e.g.
// after pkgload::load_all) registers its own class, so messages never reach
// the callback of a stale or unloaded instance.
inline std::string unique_class_name()
{
  LARGE_INTEGER counter{};
  QueryPerformanceCounter(&counter);
  return "unigd_window_class_" +
         std::to_string(reinterpret_cast<std::uintptr_t>(this_module())) + "_" +
         std::to_string(static_cast<long long>(counter.QuadPart));
}

inline bool register_window_class()
{
  WNDCLASSEXA wc{};
  wc.cbSize = sizeof(WNDCLASSEXA);
  wc.lpfnWndProc = window_callback;
  wc.hInstance = this_module();
  wc.lpszClassName = window_class_name.c_str();
  return RegisterClassExA(&wc) != 0;
}

inline HWND create_message_window()
{
  return CreateWindowExA(0, window_class_name.c_str(), "unigd", 0, 0, 0, 0, 0,
                         HWND_MESSAGE, NULL, this_module(), NULL);
}
}  // namespace

void ipc_open()
{
  const std::lock_guard<std::mutex> lock(ipc_mutex);
  if (ipc_initialized)
  {
    return;
  }
  r_thread_id = std::this_thread::get_id();

  window_class_name = unique_class_name();
  if (!register_window_class())
  {
    r_print_error("unigd: Failed to register window class.");
    return;
  }

  message_hwind = create_message_window();
  if (!message_hwind)
  {
    r_print_error("unigd: Failed to create message window.");
    UnregisterClassA(window_class_name.c_str(), this_module());
    return;
  }
  ipc_initialized = true;
}

void ipc_close()
{
  {
    const std::lock_guard<std::mutex> lock(ipc_mutex);
    if (!ipc_initialized)
    {
      return;
    }
    ipc_initialized = false;

    if (DestroyWindow(message_hwind) == 0)
    {
      r_print_error("unigd: Failed to destroy message window.");
    }
    message_hwind = nullptr;

    // Window classes registered by a DLL are not removed when it unloads.
    if (UnregisterClassA(window_class_name.c_str(), this_module()) == 0)
    {
      r_print_error("unigd: Failed to unregister window class.");
    }
  }
  // Drop tasks that can no longer run: their destructors report failure to
  // waiting callers.
  function_wrapper task;
  while (work_queue.try_pop(task))
  {
    task = function_wrapper();
  }
}

bool is_r_thread()
{
  return std::this_thread::get_id() == r_thread_id;
}

void run_queued_tasks()
{
  process_tasks();
}

void r_thread_impl(function_wrapper&& task)
{
  const std::lock_guard<std::mutex> lock(ipc_mutex);
  if (!ipc_initialized)
  {
    throw std::runtime_error("unigd IPC is not available");
  }
  work_queue.push(std::move(task));
  if (PostMessage(message_hwind, UNIGD_MESSAGE_ID, 0, 0) == 0)
  {
    throw std::runtime_error("unigd IPC: failed to notify the R thread");
  }
}

}  // namespace async
}  // namespace unigd

#endif
