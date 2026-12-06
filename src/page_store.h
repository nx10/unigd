#ifndef __UNIGD_PAGE_STORE_H__
#define __UNIGD_PAGE_STORE_H__

#include <atomic>
#include <compat/optional.hpp>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <stdint.h>
#include <string>
#include <vector>

#include "geom.h"
#include "renderers.h"
#include "unigd_external.h"

namespace unigd
{
class page_store
{
 public:
  page_store() = default;

  page_store(const page_store&) = delete;
  page_store& operator=(page_store&) = delete;
  page_store& operator=(const page_store&) = delete;

  page_store(page_store&&) = delete;
  page_store& operator=(page_store&&) = delete;

  std::experimental::optional<ex::plot_index_t> find_index(ex::plot_id_t t_id);
  std::experimental::optional<ex::plot_relative_t> normalize_index(
      ex::plot_relative_t t_index);

  bool render(ex::plot_relative_t t_index, renderers::render_target* t_renderer,
              double t_scale);
  // Renders only if the page already has the target size (and is not
  // incomplete).
  enum class render_status
  {
    rendered,
    size_mismatch,  // needs a replay at the new size first
    failed,         // the renderer could not produce output
    missing
  };
  render_status render_if_size(ex::plot_relative_t t_index,
                               renderers::render_target* t_renderer, double t_scale,
                               gvertex<double> t_target_size);
  // Like render_if_size, but looks up the plot ID under the same lock.
  render_status render_id_if_size(ex::plot_id_t t_id,
                                  renderers::render_target* t_renderer, double t_scale,
                                  gvertex<double> t_target_size);

  // A replay rewrites a page into a new page that replaces the stored one
  // when it is complete, so renders never see it half rebuilt. Writes to that
  // page go to the new page meanwhile. R thread only, one at a time (a
  // second one throws std::logic_error).
  class rewrite_scope
  {
   public:
    rewrite_scope(page_store& t_store, ex::plot_relative_t t_index,
                  gvertex<double> t_size);
    ~rewrite_scope();
    rewrite_scope(const rewrite_scope&) = delete;
    rewrite_scope& operator=(const rewrite_scope&) = delete;
    // Replace the stored page (marked incomplete if t_incomplete). Otherwise
    // it is kept.
    void commit(bool t_incomplete = false);

   private:
    page_store& m_store;
    bool m_done{false};
  };

  ex::plot_index_t append(gvertex<double> t_size);
  void clear(ex::plot_relative_t t_index, bool t_silent);
  bool remove(ex::plot_relative_t t_index, bool t_silent);
  bool remove_all();
  gvertex<double> size(ex::plot_relative_t t_index);

  void fill(ex::plot_relative_t t_index, color_t t_fill);
  void add_dc(ex::plot_relative_t t_index, renderers::DrawStream&& t_dcs, bool t_silent);
  void clip(ex::plot_relative_t t_index, grect<double> t_rect);
  void clip(ex::plot_relative_t t_index, const renderers::clip_path_ptr& t_path);

  // What a stored page draws, and its size. Never waits for R.
  struct page_stats
  {
    renderers::DrawStats stats;
    gvertex<double> size;
    std::size_t draw_calls;
  };

  // ex::plot_id_newest selects the newest page. False if there is none.
  bool stats(ex::plot_id_t t_id, page_stats* t_stats);

  ex::device_state state();
  void set_device_active(bool t_active);
  // Changes the update ID, so clients refetch.
  void touch();

  ex::find_results query(ex::plot_relative_t t_offset, ex::plot_index_t t_limit);

 private:
  std::shared_timed_mutex m_store_mutex;

  ex::plot_id_t m_id_counter = 0;
  // Renders take a reference to a page and render it without the lock. A
  // write to a page that a render still holds copies it first.
  std::vector<std::shared_ptr<renderers::Page>> m_pages{};

  struct staged_page
  {
    std::size_t pos;
    std::shared_ptr<renderers::Page> page;
  };

  std::experimental::optional<staged_page> m_staged{};
  int m_upid = 0;
  bool m_device_active = true;

  void m_inc_upid();

  inline bool m_valid_index(ex::plot_relative_t t_index);
  inline size_t m_index_to_pos(ex::plot_relative_t t_index);
  std::experimental::optional<ex::plot_index_t> m_find_index(ex::plot_id_t t_id) const;
  // Runs t_fun on the page writes to t_index go to. R thread only.
  template <typename F>
  bool m_write(ex::plot_relative_t t_index, F&& t_fun);
  static render_status m_render_if_size(const renderers::Page& t_page,
                                        renderers::render_target* t_renderer,
                                        double t_scale, gvertex<double> t_target_size);
};

}  // namespace unigd

#endif /* __UNIGD_PAGE_STORE_H__ */
