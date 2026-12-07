#ifndef __UNIGD_UNIGD_DEV_H__
#define __UNIGD_UNIGD_DEV_H__

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <cpp11/list.hpp>

#include "generic_dev.h"
#include "page_store.h"
#include "plot_history.h"
#include "unigd_external.h"

namespace unigd
{
struct GlyphFontSettings;  // unigd_dev.cpp

struct device_params
{
  int bg;
  double width;
  double height;
  double pointsize;
  cpp11::list aliases;
  bool reset_par;
  std::string extra_css;  // for the SVG style block (web fonts)
};

struct FontCacheEntry
{
  std::string file;
  unsigned int index;
  std::string name;
  int weight;
  std::string features_css;
  std::string generic;
  std::string key;  // file and index, for per-font caches
};

// Font that draws a character the main font lacks.
struct GlyphFont
{
  std::string family;
  std::string file;
  unsigned int index{0};
};

// Byte range of a text string drawn with a fallback font.
struct FallbackRun
{
  std::size_t begin;
  std::size_t end;
  GlyphFont font;
};

// Glyph metrics in points.
struct GlyphMetrics
{
  double ascent;
  double descent;
  double width;
};

struct GlyphMetricsKey
{
  const FontCacheEntry* font;  // m_font_cache entries are never erased
  double size;
  int c;

  bool operator==(const GlyphMetricsKey& t_other) const
  {
    return font == t_other.font && size == t_other.size && c == t_other.c;
  }
};

struct GlyphMetricsKeyHash
{
  std::size_t operator()(const GlyphMetricsKey& t_key) const
  {
    std::size_t h = std::hash<const void*>()(t_key.font);
    h ^= std::hash<double>()(t_key.size) + 0x9e3779b9 + (h << 6) + (h >> 2);
    h ^= std::hash<int>()(t_key.c) + 0x9e3779b9 + (h << 6) + (h >> 2);
    return h;
  }
};

// Glyph coverage and fallback fonts of one font, by code point.
struct GlyphCoverage
{
  std::unordered_map<uint32_t, bool> covered;
  std::unordered_map<uint32_t, GlyphFont> fallback;
  // by UTF-8 sequence: ASCII base with attached characters (keycaps)
  std::unordered_map<std::string, GlyphFont> sequences;
};

// A font of glyph runs, and the outlines of its glyphs by glyph ID.
struct GlyphFaceCache
{
  std::shared_ptr<const renderers::GlyphFace> face;
  std::shared_ptr<GlyphFontSettings> settings;  // for systemfonts
  bool found{false};                            // systemfonts can load it
  // Null for bitmap glyphs, which have an image per size (and per colour if
  // grey).
  std::unordered_map<uint32_t, std::shared_ptr<const renderers::GlyphOutline>> outlines;
  std::map<std::tuple<uint32_t, double, int>,
           std::shared_ptr<const renderers::GlyphOutline>>
      bitmaps;
};

class DeviceTarget
{
 public:
  int get_index() const { return m_index; }

  void set_index(int t_index)
  {
    m_void = false;
    m_index = t_index;
  }

  int get_newest_index() const { return m_newest_index; }

  void set_newest_index(int t_index) { m_newest_index = t_index; }

  bool is_void() const { return m_void; }

  void set_void()
  {
    m_void = true;
    m_index = -1;
  }

 private:
  int m_index{-1};         // current draw target
  int m_newest_index{-1};  // open draw target
  bool m_void{true};
};

class unigd_device : public generic_dev<unigd_device>
{
 public:
  // Font handling
  cpp11::list system_aliases;
  cpp11::list user_aliases;

  unigd_device(const device_params& t_params);

  // Capture par() for reset_par. Call right after create(), while this device
  // is current.
  void capture_reset_par();

  // CSS for the style block of the SVG renderers (nullptr: none). Set once
  // at construction, so any thread may read it.
  const renderers::extra_css_ptr& extra_css() const { return m_extra_css; }

  unigd_device(const unigd_device&) = delete;
  unigd_device& operator=(unigd_device&) = delete;
  unigd_device& operator=(const unigd_device&) = delete;

  unigd_device(unigd_device&&) = delete;
  unigd_device& operator=(unigd_device&&) = delete;

  bool attach_client(ex::graphics_client* t_client, UNIGD_CLIENT_ID t_client_id,
                     void* t_client_data);
  bool get_client(ex::graphics_client** t_client, UNIGD_CLIENT_ID t_client_id,
                  void** t_client_data);
  bool get_client_anonymous(ex::graphics_client** t_client, void** t_client_data);
  bool remove_client();

  // Synchronous access

  // Replays page index at a new size. An R error in the replayed code ends
  // the replay with a warning, keeping what was drawn (as R's own devices
  // do); interrupts are let through after cleanup. False if there was nothing
  // to replay: the stored page stays as it is.
  bool plt_prerender(int index, double width, double height);
  bool plt_remove(int index);
  bool plt_clear();
  bool plt_render(int index, double width, double height,
                  renderers::render_target* t_renderer, double t_scale);

  // Datastore only access

  ex::device_state plt_state();
  ex::find_results plt_query(int offset, int limit);
  int plt_index(ex::plot_id_t id);

  // Asynchronous access (any thread)

  // t_wait: see the *_wait calls in unigd_api_v1.h.
  std::unique_ptr<ex::render_data> api_render(
      ex::renderer_id_t t_renderer_id, ex::plot_id_t t_plot_id, double t_width,
      double t_height, double t_scale, std::optional<std::chrono::milliseconds> t_wait,
      UNIGD_CALL_STATUS* t_status);
  UNIGD_CALL_STATUS api_remove(ex::plot_id_t t_id,
                               std::optional<std::chrono::milliseconds> t_wait);
  UNIGD_CALL_STATUS api_clear(std::optional<std::chrono::milliseconds> t_wait);
  // What a stored plot draws. Any thread, never waits for R.
  bool api_plot_stats(ex::plot_id_t t_id, page_store::page_stats* t_stats);

  // R thread tasks must not run now: a replay, remove or clear of any unigd
  // device is in progress.
  static bool replay_in_progress();
  // R code of a recorded graphics operation (e.g. grid.draw()) or a drawing
  // primitive is in progress on this device. Replaying now would reset
  // graphics state under the running code.
  bool drawing_in_progress();

  // Called after each top-level R task (task callback registered in .onLoad).
  void on_toplevel();

 protected:
  // Device callbacks

  void dev_activate(pDevDesc dd) override;
  void dev_deactivate(pDevDesc dd) override;
  void dev_close(pDevDesc dd) override;
  void dev_clip(double x0, double x1, double y0, double y1, pDevDesc dd) override;
  void dev_size(double* left, double* right, double* bottom, double* top,
                pDevDesc dd) override;
  void dev_newPage(pGEcontext gc, pDevDesc dd) override;
  void dev_line(double x1, double y1, double x2, double y2, pGEcontext gc,
                pDevDesc dd) override;
  void dev_text(double x, double y, const char* str, double rot, double hadj,
                pGEcontext gc, pDevDesc dd) override;
  double dev_strWidth(const char* str, pGEcontext gc, pDevDesc dd) override;
  void dev_rect(double x0, double y0, double x1, double y1, pGEcontext gc,
                pDevDesc dd) override;
  void dev_circle(double x, double y, double r, pGEcontext gc, pDevDesc dd) override;
  void dev_polygon(int n, double* x, double* y, pGEcontext gc, pDevDesc dd) override;
  void dev_polyline(int n, double* x, double* y, pGEcontext gc, pDevDesc dd) override;
  void dev_path(double* x, double* y, int npoly, int* nper, Rboolean winding,
                pGEcontext gc, pDevDesc dd) override;
  void dev_mode(int mode, pDevDesc dd) override;
  void dev_metricInfo(int c, pGEcontext gc, double* ascent, double* descent,
                      double* width, pDevDesc dd) override;
  void dev_raster(unsigned int* raster, int w, int h, double x, double y, double width,
                  double height, double rot, Rboolean interpolate, pGEcontext gc,
                  pDevDesc dd) override;
  void dev_onExit(pDevDesc dd) override;
  SEXP dev_setPattern(SEXP pattern, pDevDesc dd) override;
  void dev_releasePattern(SEXP ref, pDevDesc dd) override;
  SEXP dev_setClipPath(SEXP path, SEXP ref, pDevDesc dd) override;
  void dev_releaseClipPath(SEXP ref, pDevDesc dd) override;
  SEXP dev_setMask(SEXP mask, SEXP ref, pDevDesc dd) override;
  void dev_releaseMask(SEXP ref, pDevDesc dd) override;
  SEXP dev_defineGroup(SEXP source, int op, SEXP destination, pDevDesc dd) override;
  void dev_useGroup(SEXP ref, SEXP trans, pDevDesc dd) override;
  void dev_releaseGroup(SEXP ref, pDevDesc dd) override;
  void dev_stroke(SEXP path, const pGEcontext gc, pDevDesc dd) override;
  void dev_fill(SEXP path, int rule, const pGEcontext gc, pDevDesc dd) override;
  void dev_fillStroke(SEXP path, int rule, const pGEcontext gc, pDevDesc dd) override;
  SEXP dev_capabilities(SEXP cap) override;
  void dev_glyph(int n, int* glyphs, double* x, double* y, SEXP font, double size,
                 int colour, double rot, pDevDesc dd) override;

 private:
  PlotHistory m_history;
  std::shared_ptr<page_store> m_data_store;
  const renderers::extra_css_ptr m_extra_css;

  ex::graphics_client* m_client{nullptr};
  UNIGD_CLIENT_ID m_client_id = 0;
  void* m_client_data{nullptr};

  bool replaying{false};  // Is the device replaying
  DeviceTarget m_target;

  bool m_initialized{false};

  // Set on the R thread when the device starts closing. API calls fail once
  // it is set, queued tasks skip their work, and waiting callers are released.
  std::atomic<bool> m_closing{false};

  // Guards task completion and m_closing changes, so waiting callers can not
  // miss either. Shared with queued tasks, which signal through it even when
  // they are dropped without running.
  struct wait_set
  {
    std::mutex mutex;
    std::condition_variable cv;
  };

  std::shared_ptr<wait_set> m_waits{std::make_shared<wait_set>()};

  // R's jump out of the last catch_interrupt(); run_protected() continues it.
  SEXP m_deferred_unwind{nullptr};

  // Runs t_fun. A jump out of R code in it (an interrupt or an R error, which
  // R prints) is deferred and t_interrupted returned: what t_fun did up to it
  // is the call's result (see run_protected()).
  template <typename F>
  bool catch_interrupt(F t_fun, bool t_interrupted)
  {
    try
    {
      return t_fun();
    }
    catch (const cpp11::unwind_exception& e)
    {
      m_deferred_unwind = e.token;
      return t_interrupted;
    }
  }

  // A replay, remove or clear of this device is running (R thread). Calls
  // from code it runs into these fail instead of nesting.
  bool m_rewriting{false};

  class rewrite_guard
  {
   public:
    explicit rewrite_guard(unigd_device* t_dev);
    ~rewrite_guard();
    rewrite_guard(const rewrite_guard&) = delete;
    rewrite_guard& operator=(const rewrite_guard&) = delete;

   private:
    unigd_device* m_dev;
  };

  // Notifies the client of a remove or clear. Only on success: a failure
  // leaves m_notify_pending, delivered once R is idle, so the client is never
  // called while an R jump unwinds.
  void notify_changed();

  // In plt_clear() and plt_remove(): if they fail with a notification
  // pending, queues a task that delivers it at R's next event processing
  // (task callbacks do not run after a top-level error). Runs no R code.
  struct notify_on_failure
  {
    unigd_device* dev;
    ~notify_on_failure();
  };

  // The display list belongs to the newest plot. False after removing the
  // newest plot when the one before it had no snapshot to replay: the display
  // list still holds the removed plot, so the remaining one keeps its stored
  // drawing until the next new page.
  bool m_newest_replayable{true};

  // Between mode(1) and mode(0).
  bool m_in_mode{false};
  // recordGraphics was FALSE at top level: left over from an error caught
  // inside a recorded operation (GEonExit() only runs on jumps to top level).
  bool m_record_stale{false};
  // A client got a stale-size render or a failed request while R was busy;
  // notify it once R is done.
  std::atomic<bool> m_notify_pending{false};
  void notify_if_pending();

  // > 0 while any unigd device is temporarily made current (scoped_select).
  static int s_select_depth;
  // > 0 while any unigd device replays, removes or clears (busy_scope).
  static int s_busy_depth;
  class scoped_select;
  class busy_scope;

  void flush_dc_buffer(bool t_silent);
  // After a replay that an R error or interrupt ended, reset what GEonExit()
  // would (it only runs for jumps to top level). t_record: recordGraphics
  // before the replay.
  void end_failed_replay(pDevDesc dd, Rboolean t_record);

  // Plot ID (or ex::plot_id_newest) to absolute index. R thread only.
  std::optional<int> resolve_plot_id(ex::plot_id_t t_id);

  // Bounded wait of a *_wait call: until t_deadline; t_queue false (a wait of
  // 0) queues no task at all.
  struct r_wait
  {
    std::chrono::steady_clock::time_point deadline;
    bool queue;
  };

  // Run t_fun(device) on the R thread and wait for the result, or return
  // t_fail if the device is (or starts) closing. On the R thread t_fun runs
  // inline, also with a wait of 0. t_fun returns nullopt when it
  // can not run now; the call is then queued again shortly. With t_wait, if
  // no attempt has run t_fun within it, returns t_fail and sets *t_busy.
  template <typename T, typename F>
  T run_on_r_thread(F t_fun, T t_fail, std::optional<r_wait> t_wait, bool* t_busy);
  static std::optional<r_wait> to_r_wait(std::optional<std::chrono::milliseconds> t_wait);
  // R runs tasks: send a pending notification unless R is drawing.
  void notify_if_idle();

  // Run t_fun(this) in a top-level R context (R_ToplevelExec), so R errors end
  // there (printed) instead of crossing C++ frames or being dropped
  // mid-unwind. Interrupts are handed back to R.
  template <typename T, typename F>
  std::optional<T> run_protected(F& t_fun, T t_fail);

  const FontCacheEntry& resolve_font(const char* family, int face);
  // Font fallback (UTF-8 input must be valid, see sanitize_utf8()).
  GlyphFont glyph_font(const FontCacheEntry& t_font, uint32_t t_cp);
  std::vector<FallbackRun> fallback_runs(const FontCacheEntry& t_font,
                                         const std::string& t_str);
  // False if systemfonts could not measure a part (measured as 0).
  bool str_width(const std::string& t_str, const FontCacheEntry& t_font, double t_size,
                 const std::vector<FallbackRun>& t_runs, double* t_width);
  // str_width() through m_width_cache.
  double cached_width(const std::string& t_str, const FontCacheEntry& t_font,
                      double t_size, const std::vector<FallbackRun>& t_runs);

  // set device size
  void resize_device_to_page(pDevDesc dd);

  // graphical parameters for reseting
  cpp11::list m_reset_par;

  std::map<std::pair<std::string, int>, FontCacheEntry> m_font_cache;
  std::unordered_map<std::string, GlyphCoverage> m_glyph_cache;  // by FontCacheEntry::key
  void m_lookup_coverage(const FontCacheEntry& t_font, uint32_t t_cp);

  // Last resolve_font() lookup.
  std::string m_last_family;
  int m_last_face{-1};
  const FontCacheEntry* m_last_font{nullptr};

  std::unordered_map<GlyphMetricsKey, GlyphMetrics, GlyphMetricsKeyHash> m_metrics_cache;

  // Measured string widths: the graphics engine measures a string right before
  // drawing it, dev_text() needs its width too, and replays measure it again.
  struct CachedWidth
  {
    const FontCacheEntry* font;  // m_font_cache entries are never erased
    double size;
    std::string str;
    std::vector<FallbackRun> runs;
    double width;
  };

  // By hash of font, size and string, so lookups need no key copy.
  std::unordered_map<std::size_t, std::vector<CachedWidth>> m_width_cache;
  std::size_t m_width_cache_entries{0};
  std::size_t m_width_cache_bytes{0};  // estimate
  // Last width the cache did not keep: dev_text() needs the width
  // dev_strWidth() measured right before.
  CachedWidth m_last_width{nullptr, 0, {}, {}, 0};

  // Draw calls of the running graphics operation (dropped if it fails).
  renderers::DrawStream m_dc_buffer{};

  // Patterns R has set and not released, by the index R refers to them with.
  std::vector<renderers::pattern_ptr> m_patterns;
  // The content of the tiling pattern, mask or group being recorded: drawing
  // and clipping go there instead of to the page.
  renderers::Page* m_tile{nullptr};
  // Clipping paths R has set and not released, by the index R refers to
  // them with.
  std::vector<renderers::clip_path_ptr> m_clip_paths;
  // Masks R has set and not released, by the index R refers to them with.
  std::vector<renderers::mask_ptr> m_masks;
  // The mask what is drawn now is masked with (null: none). As in R's Cairo
  // device it applies to drawing in tiles and masks too, and only setMask()
  // and releaseMask() change it. Replays start without one.
  renderers::mask_ptr m_mask;
  // Groups R has defined and not released, by the index R refers to them
  // with.
  std::vector<renderers::group_ptr> m_groups;
  // A clipping path, or the path of stroke(), fill() or fillStroke(), is
  // being recorded: what is drawn goes to its outlines in m_dc_buffer,
  // clipping is ignored.
  bool m_recording_path{false};
  // Lines add to the path being recorded: they do for stroked paths (as in
  // R's Cairo device), not for clipping paths (where they have no area).
  bool m_path_lines{false};
  // Calls of dev_onExit(), which cleans up after an error that reached top
  // level: the drawing a failed tile, mask, group or path would restore is
  // dropped as well.
  unsigned m_exits{0};

  // Draw calls are dropped: no page to draw on and no tile, mask, group or
  // path being recorded.
  bool discarding() const
  {
    return m_tile == nullptr && !m_recording_path && m_target.is_void();
  }

  // Sets the drawing of the page (or of an outer definition) aside while R
  // code draws a definition.
  class definition_scope;

  // The pattern gc fills with, or null.
  const renderers::pattern_ptr& pattern_fill(pGEcontext gc) const;
  // Runs the drawing function of a tiling pattern, mask or group and returns
  // what it drew.
  std::unique_ptr<renderers::Page> record_tile(SEXP t_fun, pDevDesc dd);
  // Runs the drawing function of a clipping path or a stroked or filled path
  // and returns its outlines.
  renderers::clip_path_ptr record_path(SEXP t_fun, bool t_winding, bool t_lines);
  // Strokes and/or fills the path t_fun draws (stroke(), fill(),
  // fillStroke()).
  void stroke_fill(SEXP t_fun, int t_rule, pGEcontext gc, bool t_stroke, bool t_fill);
  // Clips what is drawn next (on the page or tile) to t_path.
  void clip_to(const renderers::clip_path_ptr& t_path);
  // Record a new pattern, clipping path, mask or group and return its index
  // (-1: unsupported pattern).
  int new_pattern(SEXP pattern, pDevDesc dd);
  int new_clip_path(SEXP path, bool winding);
  int new_mask(SEXP mask, pDevDesc dd);
  int new_group(SEXP source, int op, SEXP destination, pDevDesc dd);

  // Fonts of glyph runs, by file, index, family, weight, style and
  // variations.
  std::unordered_map<std::string, GlyphFaceCache> m_glyph_faces;
  // Outlines and images in m_glyph_faces (all are dropped at 65536).
  std::size_t m_glyph_outlines{0};
  // Bytes of the images of bitmap glyphs in m_glyph_faces (all are dropped at
  // 64 MiB).
  std::size_t m_glyph_image_bytes{0};
  GlyphFaceCache& glyph_face(SEXP t_font);
  // The outline of glyph t_id, or for a bitmap glyph its image at t_size in
  // colour t_col; null if the font has neither.
  std::shared_ptr<const renderers::GlyphOutline> glyph_outline(GlyphFaceCache& t_face,
                                                               uint32_t t_id,
                                                               double t_size, int t_col);
};

}  // namespace unigd

#endif /* __UNIGD_UNIGD_DEV_H__ */
