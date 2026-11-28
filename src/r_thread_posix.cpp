#ifndef _WIN32
// eventloop.h uses fd_set without including sys/select.h (breaks on Termux)
// clang-format off
#include <sys/select.h>
#include <R_ext/eventloop.h>  // for addInputHandler()
// clang-format on
#include <cerrno>
#include <fcntl.h>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <unistd.h>

#include <cpp11/R.hpp>
#include <cpp11/protect.hpp>

#include "r_thread.h"

namespace unigd
{
namespace async
{
namespace
{
const int UNIGD_ACTIVITY_ID = 513;
const size_t UNIGD_PIPE_BUFFER_SIZE = 32;
threadsafe_queue<function_wrapper> work_queue;
int message_fd[2];
char message_buf[UNIGD_PIPE_BUFFER_SIZE];
InputHandler* message_input_handle{nullptr};
// Guards ipc_initialized and the pipe, so no task is queued or notified while
// ipc_close() runs.
std::mutex ipc_mutex;
bool ipc_initialized{false};
std::thread::id r_thread_id;

inline void r_print_error(const char* message)
{
  REprintf("Error (unigd IPC): %s\n", message);
}

// Runs the tasks queued so far. Later ones wait for their notification, so
// R gets control back even while clients keep queuing tasks.
inline void process_tasks()
{
  function_wrapper task;
  for (auto n = work_queue.size(); n > 0 && work_queue.try_pop(task); --n)
  {
    task.call();
  }
}

inline void empty_pipe()
{
  if (read(message_fd[0], message_buf, UNIGD_PIPE_BUFFER_SIZE) == -1)
  {
    r_print_error("Could not read from pipe");
  }
}

void input_handler(void* userData)
{
  empty_pipe();
  process_tasks();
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

  if (pipe(message_fd) == -1)
  {
    r_print_error("Could not create pipe");
    return;
  }
  // A full pipe already has a wake-up pending: never block the writer.
  const int flags = fcntl(message_fd[1], F_GETFL);
  if (flags == -1 || fcntl(message_fd[1], F_SETFL, flags | O_NONBLOCK) == -1)
  {
    r_print_error("Could not configure pipe");
    close(message_fd[0]);
    close(message_fd[1]);
    return;
  }

  message_input_handle =
      addInputHandler(R_InputHandlers, message_fd[0], input_handler, UNIGD_ACTIVITY_ID);
  if (!message_input_handle)
  {
    r_print_error("Could not add input handler");
    close(message_fd[0]);
    close(message_fd[1]);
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
    removeInputHandler(&R_InputHandlers, message_input_handle);
    message_input_handle = nullptr;
    close(message_fd[0]);
    close(message_fd[1]);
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
  if (write(message_fd[1], "h", 1) == -1 && errno != EAGAIN && errno != EWOULDBLOCK)
  {
    throw std::runtime_error("unigd IPC: could not write to pipe");
  }
}
}  // namespace async
}  // namespace unigd

#endif
