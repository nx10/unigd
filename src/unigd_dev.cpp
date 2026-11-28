
#include "unigd_dev.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>

#include <cpp11/as.hpp>
#include <cpp11/doubles.hpp>
#include <cpp11/function.hpp>
#include <cpp11/list.hpp>
#include <cpp11/strings.hpp>
#include <fmt/format.h>
#include <systemfonts.h>

#include "debug_print.h"
#include "r_thread.h"
#include "renderers.h"

namespace unigd
{
static bool is_bold(int face)
{
  return face == 2 || face == 4;
}

static bool is_italic(int face)
{
  return face == 3 || face == 4;
}

static const char* normalize_family(const char* family, int face)
{
  if (face == 5)
  {
    return "symbol";
  }
  if (family[0] == '\0')
  {
    return "sans";
  }
  return family;
}

static const char* face_key(int face)
{
  switch (face)
  {
    case 4:
      return "bolditalic";
    case 2:
      return "bold";
    case 3:
      return "italic";
    case 5:
      return "symbol";
    default:
      return "plain";
  }
}

static std::string lookup_user_alias(const char* family, const cpp11::list& aliases,
                                     int face, const char* field)
{
  if (aliases[family] == R_NilValue)
  {
    return {};
  }
  cpp11::list family_entry(aliases[family]);
  if (family_entry[face_key(face)] == R_NilValue)
  {
    return {};
  }
  cpp11::list face_entry(family_entry[face_key(face)]);
  if (face_entry[field] == R_NilValue)
  {
    return {};
  }
  return cpp11::as_cpp<std::string>(face_entry[field]);
}

static inline cpp11::list r_graphics_par_get()
{
  using namespace cpp11::literals;
  return cpp11::as_cpp<cpp11::list>(
      cpp11::package("graphics")["par"]("no.readonly"_nm = true));
}

int DeviceTarget::get_index() const
{
  return m_index;
}

void DeviceTarget::set_index(int t_index)
{
  m_void = false;
  m_index = t_index;
}

int DeviceTarget::get_newest_index() const
{
  return m_newest_index;
}

void DeviceTarget::set_newest_index(int t_index)
{
  m_newest_index = t_index;
}

bool DeviceTarget::is_void() const
{
  return m_void;
}

void DeviceTarget::set_void()
{
  m_void = true;
  m_index = -1;
}

unigd_device::unigd_device(const device_params& t_params)
    : generic_dev(t_params.width, t_params.height, t_params.pointsize, t_params.bg)
    , system_aliases(cpp11::as_cpp<cpp11::list>(t_params.aliases["system"]))
    , user_aliases(cpp11::as_cpp<cpp11::list>(t_params.aliases["user"]))
    , m_history()
    , m_client(nullptr)
{
  m_df_displaylist = true;

  m_data_store = std::make_shared<page_store>();

  m_initialized = true;
}

void unigd_device::capture_reset_par()
{
  m_reset_par = r_graphics_par_get();
}

// Makes this device current for the guard's lifetime and restores the
// previously current device afterwards. par() and display list replay act on
// the current device. (De)activation callbacks are ignored meanwhile.
class unigd_device::scoped_select
{
 public:
  explicit scoped_select(unigd_device* t_dev) : m_dev(t_dev)
  {
    m_dev->m_select_depth++;
    const int self = GEdeviceNumber(desc2GEDesc(m_dev->own_pDevDesc()));
    m_prev = curDevice();
    if (self != 0 && m_prev != self)
    {
      selectDevice(self);
      m_switched = true;
    }
  }

  ~scoped_select()
  {
    if (m_switched)
    {
      selectDevice(m_prev);
    }
    m_dev->m_select_depth--;
  }

  scoped_select(const scoped_select&) = delete;
  scoped_select& operator=(const scoped_select&) = delete;

 private:
  unigd_device* m_dev;
  int m_prev{0};
  bool m_switched{false};
};

bool unigd_device::attach_client(ex::graphics_client* t_client,
                                 UNIGD_CLIENT_ID t_client_id, void* t_client_data)
{
  if (m_client)
  {
    return false;
  }
  m_client = t_client;
  m_client_id = t_client_id;
  m_client_data = t_client_data;
  m_client->start(m_client_data);
  return true;
}

bool unigd_device::get_client(ex::graphics_client** t_client, UNIGD_CLIENT_ID t_client_id,
                              void** t_client_data)
{
  if (!m_client || (m_client_id != t_client_id))
  {
    return false;
  }
  *t_client = m_client;
  *t_client_data = m_client_data;
  return true;
}

bool unigd_device::get_client_anonymous(ex::graphics_client** t_client,
                                        void** t_client_data)
{
  *t_client = m_client;
  *t_client_data = m_client_data;
  return m_client != nullptr;
}

bool unigd_device::remove_client()
{
  if (!m_client)
  {
    return false;
  }
  m_client->close(m_client_data);
  m_client = nullptr;
  m_client_data = nullptr;
  return true;
}

const FontCacheEntry& unigd_device::resolve_font(const char* family, int face)
{
  auto key = std::make_pair(std::string(family), face);
  auto it = m_font_cache.find(key);
  if (it != m_font_cache.end())
  {
    return it->second;
  }

  const char* norm = normalize_family(family, face);

  // Resolve font file: user alias overrides systemfonts discovery
  FontSettings font = {};
  std::string alias_file = lookup_user_alias(norm, user_aliases, face, "file");
  if (!alias_file.empty())
  {
    std::strncpy(font.file, alias_file.c_str(), PATH_MAX);
    font.file[PATH_MAX] = '\0';
    font.index = 0;
    font.n_features = 0;
  }
  else
  {
    font = locate_font_with_features(norm, is_italic(face), is_bold(face));
  }

  FontCacheEntry entry;
  entry.file = font.file;
  entry.index = font.index;
  entry.weight = get_font_weight(font.file, font.index);

  // Resolve display name: system alias > user alias > font file metadata > family
  if (system_aliases[norm] != R_NilValue)
  {
    cpp11::sexp sys = system_aliases[norm];
    if (TYPEOF(sys) == STRSXP && Rf_length(sys) == 1)
    {
      entry.name = cpp11::as_cpp<std::string>(sys);
    }
  }
  if (entry.name.empty())
  {
    entry.name = lookup_user_alias(norm, user_aliases, face, "name");
  }
  if (entry.name.empty())
  {
    char buf[100];
    if (get_font_family(font.file, font.index, buf, 100))
    {
      entry.name = std::string(buf, strnlen(buf, 100));
    }
    else
    {
      entry.name = norm;
    }
  }

  // Build CSS font-feature-settings
  for (int i = 0; i < font.n_features; ++i)
  {
    auto tag = std::string_view(font.features[i].feature, 4);
    auto sep = (i == font.n_features - 1) ? ';' : ',';
    fmt::format_to(std::back_inserter(entry.features_css), "'{}' {}{}", tag,
                   font.features[i].setting, sep);
  }

  auto result = m_font_cache.emplace(std::move(key), std::move(entry));
  return result.first->second;
}

// DEVICE CALLBACKS

void unigd_device::dev_activate(pDevDesc dd)
{
  if (!m_initialized || m_select_depth > 0)
  {
    return;
  }
  debug_println("ACTIVATE");
  m_data_store->set_device_active(true);
  if (m_client)
  {
    m_client->state_change(m_client_data);
  }
}

void unigd_device::dev_deactivate(pDevDesc dd)
{
  if (!m_initialized || m_select_depth > 0)
  {
    return;
  }
  debug_println("DEACTIVATE");
  m_data_store->set_device_active(false);
  if (m_client)
  {
    m_client->state_change(m_client_data);
  }
}

void unigd_device::dev_mode(int mode, pDevDesc dd)
{
  // debug_println("MODE %i", mode);
  if (m_target.is_void() || mode == 1)
  {
    return;
  }

  flush_dc_buffer(replaying);

  if (m_client)
  {
    m_client->state_change(m_client_data);
  }
}

void unigd_device::dev_close(pDevDesc dd)
{
  debug_println("CLOSE");
  {
    const std::lock_guard<std::mutex> lock(m_wait_mutex);
    m_closing = true;
  }
  // Release API callers waiting for R thread tasks before the client is closed
  // (which may join their threads).
  m_wait_cv.notify_all();
  m_initialized = false;

  // stop accepting draw calls
  m_target.set_void();
  m_target.set_newest_index(-1);

  // shutdown client
  remove_client();

  // cleanup r session data
  m_history.clear();
}

void unigd_device::dev_metricInfo(int c, pGEcontext gc, double* ascent, double* descent,
                                  double* width, pDevDesc dd)
{
  if (c < 0)
  {
    c = -c;
  }

  const auto& font = resolve_font(gc->fontfamily, gc->fontface);

  int error = glyph_metrics(c, font.file.c_str(), font.index, gc->ps * gc->cex, 1e4,
                            ascent, descent, width);
  if (error != 0)
  {
    *ascent = 0;
    *descent = 0;
    *width = 0;
  }
  double mod = 72. / 1e4;
  *ascent *= mod;
  *descent *= mod;
  *width *= mod;
}

double unigd_device::dev_strWidth(const char* str, pGEcontext gc, pDevDesc dd)
{
  const auto& font = resolve_font(gc->fontfamily, gc->fontface);

  double width = 0.0;

  int error =
      string_width(str, font.file.c_str(), font.index, gc->ps * gc->cex, 1e4, 1, &width);

  if (error != 0)
  {
    width = 0.0;
  }

  return width * 72. / 1e4;
}

void unigd_device::dev_clip(double x0, double x1, double y0, double y1, pDevDesc dd)
{
  if (m_target.is_void())
  {
    return;
  }
  // Buffered calls belong to the previous clip region.
  if (!m_dc_buffer.empty())
  {
    flush_dc_buffer(true);
  }
  m_data_store->clip(m_target.get_index(), normalize_rect(x0, y0, x1, y1));
}

void unigd_device::dev_size(double* left, double* right, double* bottom, double* top,
                            pDevDesc dd)
{
}

/**
 * "Figure margins too large" protection.
 * Including the graphics headers and reading the values directly
 * is about 40 times faster, but is probably not allowed by CRAN.
 * Reads the current device: call inside scoped_select.
 */
inline gvertex<double> find_minsize()
{
  const auto mai = cpp11::as_cpp<cpp11::doubles>(r_graphics_par_get()["mai"]);
  const double minw = (mai[1] + mai[3]) * 72 + 1;
  const double minh = (mai[0] + mai[2]) * 72 + 1;
  return {minw, minh};
}

void unigd_device::resize_device_to_page(pDevDesc dd)
{
  int index = (m_target.is_void()) ? m_target.get_newest_index() : m_target.get_index();

  auto size = m_data_store->size(index);
  auto minsize = find_minsize();

  dd->left = 0.0;
  dd->top = 0.0;
  dd->right = std::max(size.x, minsize.x);
  dd->bottom = std::max(size.y, minsize.y);
}

void unigd_device::dev_newPage(pGEcontext gc, pDevDesc dd)
{
  const double width = dd->right;
  const double height = dd->bottom;
  const int fill = (R_ALPHA(gc->fill) == 0) ? dd->startfill : gc->fill;

  debug_print("[new_page] replaying=%i\n", replaying);
  if (!replaying)
  {
    if (m_target.get_newest_index() >= 0)  // no previous pages
    {
      debug_print("    -> record open page in history\n");
      m_history.put_last(m_target.get_newest_index(), dd);
    }
    debug_print("    -> add new page to server\n");
    m_target.set_index(m_data_store->append({width, height}));
    m_target.set_newest_index(m_target.get_index());
  }
  else
  {
    debug_print("    -> rewrite target: %i\n", m_target.get_index());
    debug_print("    -> clear page\n");
    if (!m_target.is_void())
    {
      m_data_store->clear(m_target.get_index(), true);
    }
  }
  if (!m_target.is_void())
  {
    m_data_store->fill(m_target.get_index(), fill);
  }
}

inline renderers::LineInfo gc_lineinfo(pGEcontext gc)
{
  return {gc->col,
          gc->lwd,
          gc->lty,
          static_cast<renderers::LineInfo::GC_lineend>(gc->lend),
          static_cast<renderers::LineInfo::GC_linejoin>(gc->ljoin),
          gc->lmitre};
}

inline color_t gc_fill(pGEcontext gc)
{
  return gc->fill;
}

void unigd_device::dev_line(double x1, double y1, double x2, double y2, pGEcontext gc,
                            pDevDesc dd)
{
  put(std::make_unique<renderers::Line>(gc_lineinfo(gc), gvertex<double>{x1, y1},
                                        gvertex<double>{x2, y2}));
}

void unigd_device::dev_text(double x, double y, const char* str, double rot, double hadj,
                            pGEcontext gc, pDevDesc dd)
{
  const auto& font = resolve_font(gc->fontfamily, gc->fontface);

  put(std::make_unique<renderers::Text>(
      gc->col, gvertex<double>{x, y}, str, rot, hadj,
      renderers::TextInfo{font.weight, font.features_css, font.name, gc->cex * gc->ps,
                          is_italic(gc->fontface), dev_strWidth(str, gc, dd)}));
}

void unigd_device::dev_rect(double x0, double y0, double x1, double y1, pGEcontext gc,
                            pDevDesc dd)
{
  put(std::make_unique<renderers::Rect>(gc_lineinfo(gc), gc_fill(gc),
                                        normalize_rect(x0, y0, x1, y1)));
}

void unigd_device::dev_circle(double x, double y, double r, pGEcontext gc, pDevDesc dd)
{
  put(std::make_unique<renderers::Circle>(gc_lineinfo(gc), gc_fill(gc),
                                          gvertex<double>{x, y}, r));
}

void unigd_device::dev_polygon(int n, double* x, double* y, pGEcontext gc, pDevDesc dd)
{
  std::vector<gvertex<double>> points(n);
  for (int i = 0; i < n; ++i)
  {
    points[i] = {x[i], y[i]};
  }
  put(std::make_unique<renderers::Polygon>(gc_lineinfo(gc), gc_fill(gc),
                                           std::move(points)));
}

void unigd_device::dev_polyline(int n, double* x, double* y, pGEcontext gc, pDevDesc dd)
{
  std::vector<gvertex<double>> points(n);
  for (int i = 0; i < n; ++i)
  {
    points[i] = {x[i], y[i]};
  }
  put(std::make_unique<renderers::Polyline>(gc_lineinfo(gc), std::move(points)));
}

void unigd_device::dev_path(double* x, double* y, int npoly, int* nper, Rboolean winding,
                            pGEcontext gc, pDevDesc dd)
{
  std::vector<int> vnper(nper, nper + npoly);
  int npoints = 0;
  for (const auto& val : vnper)
  {
    npoints += val;
  }
  std::vector<gvertex<double>> points(npoints);
  for (int i = 0; i < npoints; ++i)
  {
    points[i] = {x[i], y[i]};
  }

  put(std::make_unique<renderers::Path>(gc_lineinfo(gc), gc_fill(gc), std::move(points),
                                        std::move(vnper), winding));
}

void unigd_device::dev_raster(unsigned int* raster, int w, int h, double x, double y,
                              double width, double height, double rot,
                              Rboolean interpolate, pGEcontext gc, pDevDesc dd)
{
  const double abs_height = std::fabs(height);
  const double abs_width = std::fabs(width);

  std::vector<unsigned int> vraster(raster, raster + (w * h));
  put(std::make_unique<renderers::Raster>(
      std::move(vraster), gvertex<int>{w, h},
      grect<double>{x, y - abs_height, abs_width, abs_height}, rot, interpolate));
}

// OTHER

void unigd_device::put(std::unique_ptr<renderers::DrawCall>&& t_dc)
{
  if (m_target.is_void())
  {
    return;
  }

  m_dc_buffer.emplace_back(std::move(t_dc));
}

void unigd_device::flush_dc_buffer(bool t_silent)
{
  m_data_store->add_dc(m_target.get_index(), std::move(m_dc_buffer), t_silent);
  m_dc_buffer = std::vector<std::unique_ptr<unigd::renderers::DrawCall>>();
}

// index must be a normalized (absolute) page index.
void unigd_device::plt_prerender(int index, double width, double height)
{
  pDevDesc dd = own_pDevDesc();
  if (dd == nullptr)
  {
    return;
  }
  scoped_select select(this);

  debug_print("[render_page] index=%i\n", index);

  replaying = true;
  m_data_store->resize(index, {width, height});  // this also clears
  if (index == m_target.get_newest_index())
  {
    m_target.set_index(index);
    debug_print("    -> open page. target_index=%i\n", m_target.get_index());
    resize_device_to_page(dd);
    PlotHistory::replay_current(dd);  // replay active page
  }
  else
  {
    debug_print("    -> old page. target_newest_index=%i\n", m_target.get_newest_index());
    m_history.put_current(m_target.get_newest_index(), dd);

    m_target.set_index(index);
    resize_device_to_page(dd);
    m_history.play(m_target.get_index(), dd);
    m_target.set_void();
    resize_device_to_page(dd);
    m_history.play(m_target.get_newest_index(), dd);  // recreate previous state
    m_target.set_index(
        m_target.get_newest_index());  // set target to open page for new draw calls
  }
  replaying = false;
}

bool unigd_device::plt_clear()
{
  // clear store
  bool r = m_data_store->remove_all();

  // clear history
  m_history.clear();
  m_target.set_void();
  m_target.set_newest_index(-1);

  if (m_reset_par.size() != 0 && own_pDevDesc() != nullptr)
  {
    scoped_select select(this);
    const auto par = cpp11::package("graphics")["par"];
    par(m_reset_par);
  }

  if (m_client)
  {
    m_client->state_change(m_client_data);
  }

  return r;
}

bool unigd_device::plt_remove(int index)
{
  pDevDesc dd = own_pDevDesc();
  const auto index_norm = m_data_store->normalize_index(index);
  if (dd == nullptr || !index_norm)
  {
    return false;
  }
  index = *index_norm;

  // remove from store
  if (!m_data_store->remove(index, false))
  {
    return false;
  }

  // remove from history
  debug_print("[hist_remove] index = %i\n", index);
  m_history.remove(index);

  const int newest = m_target.get_newest_index();
  if (index == newest)
  {
    if (index > 0)
    {
      debug_print("   -> last removed replay new last\n");
      scoped_select select(this);
      replaying = true;
      m_target.set_index(newest - 1);
      resize_device_to_page(dd);
      m_history.play(newest - 1, dd);  // recreate state of the element before last
      replaying = false;
    }
    else
    {
      m_target.set_void();
    }
  }
  else if (index < newest && !m_target.is_void() && m_target.get_index() > index)
  {
    // later pages moved down by one
    m_target.set_index(m_target.get_index() - 1);
  }
  m_target.set_newest_index(newest - 1);

  if (m_client)
  {
    m_client->state_change(m_client_data);
  }

  return true;
}

bool unigd_device::plt_render(int index, double width, double height,
                              renderers::render_target* t_renderer, double t_scale)
{
  const auto index_norm = m_data_store->normalize_index(index);

  if (!index_norm.has_value())
  {
    return false;
  }

  debug_println("check cached size");
  if (m_data_store->render_if_size(*index_norm, t_renderer, t_scale, {width, height}))
  {
    return true;
  }
  else
  {
    debug_println("graphics engine rerender");
    plt_prerender(*index_norm, width, height);
  }
  debug_println("render");
  return m_data_store->render(*index_norm, t_renderer, t_scale);
}

int unigd_device::plt_index(ex::plot_id_t id)
{
  return m_data_store->find_index(id).value_or(-1);
}

ex::device_state unigd_device::plt_state()
{
  return m_data_store->state();
}

ex::find_results unigd_device::plt_query(int offset, int limit)
{
  return m_data_store->query(offset, limit);
}

std::experimental::optional<int> unigd_device::resolve_plot_id(ex::plot_id_t t_id)
{
  if (t_id == ex::plot_id_newest)
  {
    return m_data_store->normalize_index(-1);
  }
  const auto index = m_data_store->find_index(t_id);
  if (!index)
  {
    return std::experimental::nullopt;
  }
  return static_cast<int>(*index);
}

template <typename T, typename F>
T unigd_device::run_on_r_thread(F t_fun, T t_fail)
{
  if (m_closing)
  {
    return t_fail;
  }
  if (async::is_r_thread())
  {
    return t_fun(this);
  }

  struct call_state
  {
    explicit call_state(T t_value) : value(t_value) {}

    bool done{false};
    T value;
  };

  auto state = std::make_shared<call_state>(t_fail);
  auto self = std::static_pointer_cast<unigd_device>(this->shared_from_this());

  async::r_thread(
      [self, state, t_fun, t_fail]() mutable
      {
        // Release the reference here, so the device is never destroyed off the
        // R thread.
        const auto dev = std::move(self);
        T result = t_fail;
        // A task that runs after the device started closing does nothing.
        if (!dev->m_closing)
        {
          try
          {
            result = t_fun(dev.get());
          }
          catch (...)
          {
            result = t_fail;
          }
        }
        {
          const std::lock_guard<std::mutex> lock(dev->m_wait_mutex);
          state->value = result;
          state->done = true;
        }
        dev->m_wait_cv.notify_all();
      });

  // dev_close() wakes this up, so dev.off() can join this thread even while the
  // task is still queued.
  std::unique_lock<std::mutex> lock(m_wait_mutex);
  m_wait_cv.wait(lock, [&] { return state->done || m_closing.load(); });
  return state->done ? state->value : t_fail;
}

bool unigd_device::api_remove(ex::plot_id_t t_id)
{
  try
  {
    return run_on_r_thread(
        [t_id](unigd_device* dev)
        {
          const auto index = dev->resolve_plot_id(t_id);
          return index && dev->plt_remove(*index);
        },
        false);
  }
  catch (...)
  {
  }
  return false;
}

bool unigd_device::api_clear()
{
  try
  {
    return run_on_r_thread([](unigd_device* dev) { return dev->plt_clear(); }, false);
  }
  catch (...)
  {
  }
  return false;
}

std::unique_ptr<ex::render_data> unigd_device::api_render(ex::renderer_id_t t_renderer_id,
                                                          ex::plot_id_t t_plot_id,
                                                          double t_width, double t_height,
                                                          double t_scale)
{
  try
  {
    if (m_closing)
    {
      return nullptr;
    }

    renderers::renderer_map_entry ren;
    if (!renderers::find(t_renderer_id, &ren))
    {
      return nullptr;
    }

    // Shared with the R thread task, which may outlive this call.
    auto renderer =
        std::make_shared<std::unique_ptr<renderers::render_target>>(ren.generator());

    const bool cached =
        (t_plot_id == ex::plot_id_newest)
            ? m_data_store->render_if_size(-1, renderer->get(), t_scale,
                                           {t_width, t_height})
            : m_data_store->render_id_if_size(t_plot_id, renderer->get(), t_scale,
                                              {t_width, t_height});
    if (!cached &&
        !run_on_r_thread(
            [renderer, t_plot_id, t_width, t_height, t_scale](unigd_device* dev)
            {
              const auto index = dev->resolve_plot_id(t_plot_id);
              return index &&
                     dev->plt_render(*index, t_width, t_height, renderer->get(), t_scale);
            },
            false))
    {
      return nullptr;
    }
    // The task (if any) has finished with the renderer.
    return std::move(*renderer);
  }
  catch (...)
  {
  }
  return nullptr;
}

}  // namespace unigd
