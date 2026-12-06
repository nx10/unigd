#ifndef __UNIGD_ASYNC_UTILS_H__
#define __UNIGD_ASYNC_UTILS_H__

#include <functional>
#include <memory>
#include <mutex>
#include <queue>

namespace unigd
{

namespace async
{

template <typename T>
class threadsafe_queue
{
 private:
  mutable std::mutex mut;
  std::queue<T> data_queue;

 public:
  threadsafe_queue() {}

  void push(T&& new_value)
  {
    std::lock_guard<std::mutex> lk(mut);
    data_queue.push(std::move(new_value));
  }

  bool try_pop(T& value)
  {
    std::lock_guard<std::mutex> lk(mut);
    if (data_queue.empty())
    {
      return false;
    }
    value = std::move(data_queue.front());
    data_queue.pop();
    return true;
  }

  std::size_t size() const
  {
    std::lock_guard<std::mutex> lk(mut);
    return data_queue.size();
  }

  bool empty() const
  {
    std::lock_guard<std::mutex> lk(mut);
    return data_queue.empty();
  }
};

class function_wrapper
{
  struct impl_base
  {
    virtual void call() = 0;

    virtual ~impl_base() {}
  };

  std::unique_ptr<impl_base> impl;

  template <typename F>
  struct impl_type : impl_base
  {
    F f;

    impl_type(F&& f_) : f(std::move(f_)) {}

    void call() { f(); }
  };

 public:
  function_wrapper() = default;

  template <typename F>
  function_wrapper(F&& f) : impl(new impl_type<F>(std::move(f)))
  {
  }

  void call() { impl->call(); }

  function_wrapper(function_wrapper&& other) : impl(std::move(other.impl)) {}

  function_wrapper& operator=(function_wrapper&& other)
  {
    impl = std::move(other.impl);
    return *this;
  }

  function_wrapper(const function_wrapper&) = delete;
  function_wrapper(function_wrapper&) = delete;
  function_wrapper& operator=(const function_wrapper&) = delete;
};
}  // namespace async

}  // namespace unigd

#endif /* __UNIGD_ASYNC_UTILS_H__ */
