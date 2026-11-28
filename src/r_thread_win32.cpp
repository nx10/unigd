#ifdef _WIN32
#include "r_thread.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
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
const UINT_PTR UNIGD_TIMER_ID = 217;
threadsafe_queue<function_wrapper> work_queue;
// A message or timer will run the queue: producers post no message.
std::atomic<bool> notified{false};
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

// Wakes the R thread for the tasks left after a batch, after at least
// t_delay. Falls back to a message if the timer can not be set.
inline void wake_later(UINT t_delay)
{
  // Not after ipc_close(): SetTimer() without a window makes a thread timer.
  if (!message_hwind || (SetTimer(message_hwind, UNIGD_TIMER_ID, t_delay, nullptr) == 0 &&
                         PostMessage(message_hwind, UNIGD_MESSAGE_ID, 0, 0) == 0))
  {
    notified = false;  // the next task posts again
  }
}

// Runs the tasks queued so far. R's event loop dispatches messages until none
// are left, so tasks queued meanwhile post nothing (notified) and wait for
// the timer: WM_TIMER comes only once no other message is pending, at the
// earliest after as long as the batch took (up to 500 ms), so R keeps about
// half of its thread while clients keep queuing tasks. WM_TIMER has the
// lowest priority: constant other traffic (e.g. a Tcl/Tk window that repaints
// nonstop) delays these tasks. Tasks do not jump (they run R code under
// R_ToplevelExec and std::packaged_task catches exceptions), and none of our
// wakeups is pending while they run, so this is not re-entered from R's event
// processing.
inline void process_tasks()
{
  notified = true;
  const auto start = std::chrono::steady_clock::now();
  function_wrapper task;
  for (auto n = work_queue.size(); n > 0 && work_queue.try_pop(task); --n)
  {
    task.call();
  }
  const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start)
                        .count();
  // At most 500 ms, so a long batch does not hold up the rest while R is idle.
  const auto delay = static_cast<UINT>(
      std::min<long long>(std::max<long long>(USER_TIMER_MINIMUM, took), 500));
  if (!work_queue.empty())
  {
    wake_later(delay);
    return;
  }
  notified = false;
  // A task queued right before the store above posted nothing.
  if (!work_queue.empty() && !notified.exchange(true))
  {
    wake_later(delay);
  }
}

LRESULT CALLBACK window_callback(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
  switch (message)
  {
    case UNIGD_MESSAGE_ID:
      process_tasks();
      return 0;
    case WM_TIMER:
      if (wParam != UNIGD_TIMER_ID)
      {
        return DefWindowProc(hWnd, message, wParam, lParam);
      }
      KillTimer(hWnd, UNIGD_TIMER_ID);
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
  notified = false;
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

    // Also destroys its timer.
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
  if (!notified.exchange(true) && PostMessage(message_hwind, UNIGD_MESSAGE_ID, 0, 0) == 0)
  {
    notified = false;
    throw std::runtime_error("unigd IPC: failed to notify the R thread");
  }
}

}  // namespace async
}  // namespace unigd

#endif
