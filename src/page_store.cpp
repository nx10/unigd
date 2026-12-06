
#include "page_store.h"

#include <atomic>
#include <cmath>
#include <iostream>
#include <stdexcept>

#include "unigd_commons.h"

// Do not include any R headers here!

namespace unigd
{
inline bool page_store::m_valid_index(ex::plot_relative_t t_index)
{
  const auto psize = static_cast<ex::plot_relative_t>(m_pages.size());
  return (psize > 0 && (t_index >= -psize && t_index < psize));
}

inline std::size_t page_store::m_index_to_pos(ex::plot_relative_t t_index)
{
  return (t_index < 0 ? (m_pages.size() + t_index) : t_index);
}

std::experimental::optional<ex::plot_relative_t> page_store::normalize_index(
    ex::plot_relative_t t_index)
{
  const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
  if (!m_valid_index(t_index))
  {
    return std::experimental::nullopt;
  }
  return m_index_to_pos(t_index);
}

ex::plot_index_t page_store::append(gvertex<double> t_size)
{
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);
  m_pages.emplace_back(std::make_shared<renderers::Page>(m_id_counter, t_size));

  m_id_counter = incwrap(m_id_counter);
  if (m_id_counter == ex::plot_id_newest)
  {
    m_id_counter = 0;
  }

  return static_cast<ex::plot_index_t>(m_pages.size() - 1);
}

// Writes go to the new page of a rewrite, to the stored page in place if no
// render holds it, or else to a copy that replaces it. The copy shares the
// full chunks of the draw stream and is made outside the lock; only the R thread writes,
// so the page does not change meanwhile.
template <typename F>
bool page_store::m_write(ex::plot_relative_t t_index, F&& t_fun)
{
  std::shared_ptr<renderers::Page> shared;
  {
    const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);
    if (!m_valid_index(t_index))
    {
      return false;
    }
    const auto pos = m_index_to_pos(t_index);
    if (m_staged && m_staged->pos == pos)
    {
      t_fun(*m_staged->page);
      return true;
    }
    auto& page = m_pages[pos];
    if (page.use_count() == 1)
    {
      // use_count() is a relaxed load. Renders drop their reference with a
      // release decrement; this fence orders their reads of the page before
      // the writes below.
      std::atomic_thread_fence(std::memory_order_acquire);
      t_fun(*page);
      return true;
    }
    shared = page;
  }
  auto copy = std::make_shared<renderers::Page>(shared->clone());
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);
  if (!m_valid_index(t_index))
  {
    return false;
  }
  auto& page = m_pages[m_index_to_pos(t_index)];
  if (page == shared)
  {
    page = std::move(copy);
  }
  else
  {
    // Not expected (single writer): copy what is there now.
    page = std::make_shared<renderers::Page>(page->clone());
  }
  t_fun(*page);
  return true;
}

void page_store::add_dc(ex::plot_relative_t t_index, renderers::DrawStream&& t_dcs,
                        bool t_silent)
{
  if (m_write(t_index, [&](renderers::Page& t_page) { t_page.put(std::move(t_dcs)); }) &&
      !t_silent)
  {
    touch();
  }
}

void page_store::clear(ex::plot_relative_t t_index, bool t_silent)
{
  {
    const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);
    if (!m_valid_index(t_index))
    {
      return;
    }
    const auto pos = m_index_to_pos(t_index);
    if (m_staged && m_staged->pos == pos)
    {
      m_staged->page->clear();
    }
    else if (m_pages[pos].use_count() == 1)
    {
      std::atomic_thread_fence(std::memory_order_acquire);  // see m_write()
      m_pages[pos]->clear();
    }
    else
    {
      // A render holds it: start a fresh page instead of copying.
      const auto& old = m_pages[pos];
      auto fresh = std::make_shared<renderers::Page>(old->id, old->size);
      fresh->fill = old->fill;
      m_pages[pos] = std::move(fresh);
    }
    if (!t_silent)
    {
      m_inc_upid();
    }
  }
}

bool page_store::remove(ex::plot_relative_t t_index, bool t_silent)
{
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);

  if (!m_valid_index(t_index))
  {
    return false;
  }
  auto index = m_index_to_pos(t_index);

  m_pages.erase(m_pages.begin() + index);
  if (m_staged)
  {
    if (m_staged->pos == index)
    {
      m_staged = std::experimental::nullopt;
    }
    else if (m_staged->pos > index)
    {
      m_staged->pos--;
    }
  }
  if (!t_silent)  // if it was the last page
  {
    m_inc_upid();
  }
  return true;
}

bool page_store::remove_all()
{
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);

  if (m_pages.empty())
  {
    return false;
  }
  /*for (auto &p : m_pages)
  {
    p.clear();
  }*/
  m_pages.clear();
  m_staged = std::experimental::nullopt;
  m_inc_upid();
  return true;
}

void page_store::fill(ex::plot_relative_t t_index, color_t t_fill)
{
  m_write(t_index, [&](renderers::Page& t_page) { t_page.fill = t_fill; });
}

unigd::gvertex<double> page_store::size(ex::plot_relative_t t_index)
{
  const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
  if (!m_valid_index(t_index))
  {
    return {10, 10};
  }
  auto index = m_index_to_pos(t_index);
  if (m_staged && m_staged->pos == index)
  {
    return m_staged->page->size;
  }
  return m_pages[index]->size;
}

void page_store::clip(ex::plot_relative_t t_index, grect<double> t_rect)
{
  m_write(t_index, [&](renderers::Page& t_page) { t_page.clip(t_rect); });
}

void page_store::clip(ex::plot_relative_t t_index, const renderers::clip_path_ptr& t_path)
{
  m_write(t_index, [&](renderers::Page& t_page) { t_page.clip(t_path); });
}

page_store::rewrite_scope::rewrite_scope(page_store& t_store, ex::plot_relative_t t_index,
                                         gvertex<double> t_size)
    : m_store(t_store)
{
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store.m_store_mutex);
  if (m_store.m_staged)
  {
    throw std::logic_error("unigd: a page rewrite is already in progress");
  }
  if (!m_store.m_valid_index(t_index))
  {
    m_done = true;
    return;
  }
  const auto pos = m_store.m_index_to_pos(t_index);
  const auto& old = m_store.m_pages[pos];
  auto page = std::make_shared<renderers::Page>(old->id, t_size);
  page->fill = old->fill;
  m_store.m_staged = staged_page{pos, std::move(page)};
}

void page_store::rewrite_scope::commit(bool t_incomplete)
{
  if (m_done)
  {
    return;
  }
  m_done = true;
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store.m_store_mutex);
  if (m_store.m_staged)
  {
    m_store.m_staged->page->incomplete = t_incomplete;
    m_store.m_pages[m_store.m_staged->pos] = std::move(m_store.m_staged->page);
    m_store.m_staged = std::experimental::nullopt;
  }
}

page_store::rewrite_scope::~rewrite_scope()
{
  if (m_done)
  {
    return;
  }
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store.m_store_mutex);
  m_store.m_staged = std::experimental::nullopt;
}

bool page_store::render(ex::plot_relative_t t_index, renderers::render_target* t_renderer,
                        double t_scale)
{
  std::shared_ptr<const renderers::Page> page;
  {
    const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
    if (!m_valid_index(t_index))
    {
      return false;
    }
    page = m_pages[m_index_to_pos(t_index)];
  }
  t_renderer->render(*page, std::fabs(t_scale));
  return t_renderer->ok();
}

page_store::render_status page_store::render_if_size(ex::plot_relative_t t_index,
                                                     renderers::render_target* t_renderer,
                                                     double t_scale,
                                                     gvertex<double> t_target_size)
{
  std::shared_ptr<const renderers::Page> page;
  {
    const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
    if (!m_valid_index(t_index))
    {
      return render_status::missing;
    }
    page = m_pages[m_index_to_pos(t_index)];
  }
  return m_render_if_size(*page, t_renderer, t_scale, t_target_size);
}

page_store::render_status page_store::render_id_if_size(
    ex::plot_id_t t_id, renderers::render_target* t_renderer, double t_scale,
    gvertex<double> t_target_size)
{
  std::shared_ptr<const renderers::Page> page;
  {
    const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
    const auto index = m_find_index(t_id);
    if (!index)
    {
      return render_status::missing;
    }
    page = m_pages[*index];
  }
  return m_render_if_size(*page, t_renderer, t_scale, t_target_size);
}

page_store::render_status page_store::m_render_if_size(
    const renderers::Page& t_page, renderers::render_target* t_renderer, double t_scale,
    gvertex<double> t_target_size)
{
  // get current state
  gvertex<double> old_size = t_page.size;

  if (t_target_size.x < 0.1)
  {
    t_target_size.x = old_size.x;
  }
  if (t_target_size.y < 0.1)
  {
    t_target_size.y = old_size.y;
  }

  // Check if replay needed
  if (t_page.incomplete || std::fabs(t_target_size.x - old_size.x) > 0.1 ||
      std::fabs(t_target_size.y - old_size.y) > 0.1)
  {
    return render_status::size_mismatch;
  }

  t_renderer->render(t_page, std::fabs(t_scale));
  return t_renderer->ok() ? render_status::rendered : render_status::failed;
}

std::experimental::optional<ex::plot_index_t> page_store::find_index(ex::plot_id_t t_id)
{
  const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
  return m_find_index(t_id);
}

std::experimental::optional<ex::plot_index_t> page_store::m_find_index(
    ex::plot_id_t t_id) const
{
  for (std::size_t i = 0; i != m_pages.size(); i++)
  {
    if (m_pages[i]->id == t_id)
    {
      return static_cast<ex::plot_index_t>(i);
    }
  }
  return std::experimental::nullopt;
}

bool page_store::stats(ex::plot_id_t t_id, page_stats* t_stats)
{
  const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
  std::size_t pos;
  if (t_id == ex::plot_id_newest)
  {
    if (m_pages.empty())
    {
      return false;
    }
    pos = m_pages.size() - 1;
  }
  else
  {
    const auto index = m_find_index(t_id);
    if (!index)
    {
      return false;
    }
    pos = *index;
  }
  // Writes to stored pages hold the lock exclusively (see m_write()).
  const renderers::Page& page = *m_pages[pos];
  *t_stats = {page.stats(), page.size, page.dcs.size()};
  return true;
}

void page_store::m_inc_upid()
{
  m_upid = incwrap(m_upid);
}

unigd_device_state page_store::state()
{
  const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);
  return {m_upid, static_cast<ex::plot_index_t>(m_pages.size()), m_device_active};
}

void page_store::touch()
{
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);
  m_inc_upid();
}

void page_store::set_device_active(bool t_active)
{
  const std::unique_lock<std::shared_timed_mutex> w_lock(m_store_mutex);
  m_device_active = t_active;
}

ex::find_results page_store::query(ex::plot_relative_t t_offset, ex::plot_id_t t_limit)
{
  const std::shared_lock<std::shared_timed_mutex> r_lock(m_store_mutex);

  if (!m_valid_index(t_offset))
  {
    return {{m_upid, static_cast<ex::plot_index_t>(m_pages.size()), m_device_active}, {}};
  }
  auto index = m_index_to_pos(t_offset);
  if (t_limit <= 0)
  {
    t_limit = static_cast<ex::plot_id_t>(m_pages.size());
  }
  auto end = std::min(m_pages.size(), index + static_cast<std::size_t>(t_limit));

  std::vector<ex::plot_id_t> res(end - index);
  for (std::size_t i = index; i != end; i++)
  {
    res[i - index] = m_pages[i]->id;
  }
  return {{m_upid, static_cast<ex::plot_index_t>(m_pages.size()), m_device_active}, res};
}

}  // namespace unigd
