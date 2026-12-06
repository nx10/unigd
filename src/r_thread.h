#ifndef __UNIGD_R_THREAD_H__
#define __UNIGD_R_THREAD_H__

#include <future>
#include <thread>
#include <type_traits>

#include "async_utils.h"

namespace unigd
{
namespace async
{
void ipc_open();
void ipc_close();

// Runs queued tasks now. R thread only (used by tests).
void run_queued_tasks();

// Queues f for the R thread. Throws std::runtime_error if IPC is unavailable.
void r_thread_impl(function_wrapper&& f);

// Shared by r_thread_posix.cpp and r_thread_win32.cpp.
namespace detail
{
inline threadsafe_queue<function_wrapper> work_queue;
// Set by ipc_open().
inline std::thread::id r_thread_id;

// Runs the tasks queued so far. Later ones wait for their notification, so R
// gets control back even while clients keep queuing tasks.
inline void run_batch()
{
  function_wrapper task;
  for (auto n = work_queue.size(); n > 0 && work_queue.try_pop(task); --n)
  {
    task.call();
  }
}

// Drops the queued tasks: their destructors report failure to waiting callers.
inline void drop_tasks()
{
  function_wrapper task;
  while (work_queue.try_pop(task))
  {
    task = function_wrapper();
  }
}
}  // namespace detail

// Whether the caller runs on the thread that called ipc_open() (R's main thread).
inline bool is_r_thread()
{
  return std::this_thread::get_id() == detail::r_thread_id;
}

template <typename FunctionType>
std::future<std::invoke_result_t<FunctionType>> r_thread(FunctionType f)
{
  using result_type = std::invoke_result_t<FunctionType>;
  std::packaged_task<result_type()> task(std::move(f));
  std::future<result_type> res(task.get_future());
  r_thread_impl(std::move(task));
  return res;
}

}  // namespace async
}  // namespace unigd

#endif /* __UNIGD_R_THREAD_H__ */
