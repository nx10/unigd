#include <R_ext/Utils.h>
#include <algorithm>  // std::max
#include <cerrno>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <cpp11/as.hpp>
#include <cpp11/data_frame.hpp>
#include <cpp11/function.hpp>
#include <cpp11/integers.hpp>
#include <cpp11/list.hpp>
#include <cpp11/logicals.hpp>
#include <cpp11/raws.hpp>
#include <cpp11/strings.hpp>

#include "debug_print.h"
#include "generic_dev.h"
#include "r_thread.h"
#include "renderer_svg.h"
#include "renderers.h"
#include "unigd_dev.h"
#include "unigd_version.h"
#include "uuid.h"

namespace
{
inline std::shared_ptr<unigd::unigd_device> validate_unigddev(int devnum)
{
  auto a = unigd::unigd_device::from_device_number(devnum);
  if (a == nullptr)
  {
    cpp11::stop("Not a valid device number");
  }
  return a;
}

}  // namespace

[[cpp11::register]] int unigd_ugd_(std::string bg, double width, double height,
                                   double pointsize, cpp11::list aliases, bool reset_par)
{
  int ibg = R_GE_str2col(bg.c_str());

  const unigd::device_params dparams{ibg, width, height, pointsize, aliases, reset_par};

  auto dev = std::make_shared<unigd::unigd_device>(dparams);
  const int devnum = dev->create("unigd");
  if (reset_par)
  {
    // The new device is current now, so par() reads its parameters.
    dev->capture_reset_par();
  }
  return devnum;
}

[[cpp11::register]] cpp11::list unigd_state_(int devnum)
{
  auto dev = validate_unigddev(devnum);

  const auto state = dev->plt_state();

  cpp11::sexp client_info;
  unigd::ex::graphics_client* client;
  void* client_data;
  if (dev->get_client_anonymous(&client, &client_data))
  {
    client_info = cpp11::writable::strings({std::string(client->info(client_data))});
  }
  else
  {
    client_info = R_NilValue;
  }

  using namespace cpp11::literals;
  return cpp11::writable::list{"hsize"_nm = state.hsize, "upid"_nm = state.upid,
                               "active"_nm = state.active, "client"_nm = client_info};
}

[[cpp11::register]] cpp11::list unigd_info_(int devnum)
{
  /*auto dev = validate_unigddev(devnum);*/

  using namespace cpp11::literals;
  return cpp11::writable::list{"version"_nm =
                                   cpp11::writable::list{"unigd"_nm = UNIGD_VERSION}};
}

[[cpp11::register]] cpp11::data_frame unigd_renderers_()
{
  using namespace cpp11::literals;

  const auto renderers = unigd::renderers::renderers();

  cpp11::writable::list rens{static_cast<R_xlen_t>(renderers->size())};

  const R_xlen_t nren = renderers->size();
  cpp11::writable::strings ren_id{nren};
  cpp11::writable::strings ren_mime{nren};
  cpp11::writable::strings ren_ext{nren};
  cpp11::writable::strings ren_name{nren};
  cpp11::writable::strings ren_type{nren};
  cpp11::writable::logicals ren_text;
  ren_text.resize(nren);  // R cpp11 bug?
  cpp11::writable::strings ren_descr{nren};

  R_xlen_t i = 0;
  for (auto it = renderers->begin(); it != renderers->end(); it++)
  {
    ren_id[i] = it->second.info.id;
    ren_mime[i] = it->second.info.mime;
    ren_ext[i] = it->second.info.fileext;
    ren_name[i] = it->second.info.name;
    ren_type[i] = it->second.info.type;
    ren_text[i] = it->second.info.text;
    ren_descr[i] = it->second.info.description;
    i++;
  }

  return cpp11::writable::data_frame(
      {"id"_nm = ren_id, "mime"_nm = ren_mime, "ext"_nm = ren_ext, "name"_nm = ren_name,
       "type"_nm = ren_type, "text"_nm = ren_text, "descr"_nm = ren_descr});
}

[[cpp11::register]] int unigd_plot_find_(int devnum, int plot_id)
{
  auto dev = validate_unigddev(devnum);
  auto page = dev->plt_index(plot_id);
  if (page == -1)
  {
    cpp11::stop("Not a valid plot ID.");
  }
  return page;
}

namespace
{
// Nested replays (e.g. from plotting code that a replay runs) would rewrite
// pages under the running one.
[[noreturn]] void stop_replaying()
{
  cpp11::stop("A unigd plot is being replayed, removed or cleared. Try again after it.");
}

std::unique_ptr<unigd::renderers::render_target> render_page(
    int devnum, int page, double width, double height, double zoom,
    const std::string& renderer_id, unigd::renderers::renderer_map_entry* ren)
{
  auto dev = validate_unigddev(devnum);
  if ((width >= 0 || height >= 0) && unigd::unigd_device::replay_in_progress())
  {
    stop_replaying();
  }

  if (width < 0 || height < 0)
  {
    zoom = 1;
  }

  if (!unigd::renderers::find(renderer_id, ren))
  {
    cpp11::stop("Not a valid renderer ID.");
  }
  auto renderer = ren->generator();
  if (!dev->plt_render(page, width / zoom, height / zoom, renderer.get(), zoom))
  {
    cpp11::stop(renderer->ok() ? "Plot does not exist." : "Rendering failed.");
  }
  return renderer;
}
}  // namespace

[[cpp11::register]] SEXP unigd_render_(int devnum, int page, double width, double height,
                                       double zoom, std::string renderer_id)
{
  unigd::renderers::renderer_map_entry ren;
  const auto renderer = render_page(devnum, page, width, height, zoom, renderer_id, &ren);

  const uint8_t* buf;
  size_t buf_size;
  renderer->get_data(&buf, &buf_size);

  if (ren.info.text)
  {
    if (buf_size > static_cast<size_t>(INT_MAX))
    {
      cpp11::stop("Rendered plot is too large for an R string, use ugd_save().");
    }
    const char* str = reinterpret_cast<const char*>(buf);
    return cpp11::writable::strings({cpp11::r_string(
        cpp11::safe[Rf_mkCharLenCE](str, static_cast<int>(buf_size), CE_UTF8))});
  }
  else
  {
    return cpp11::writable::raws(buf, buf + buf_size);
  }
}

namespace
{
#ifdef _WIN32
// UTF-16 copy of a valid UTF-8 string, for the wide-character file API.
std::wstring utf8_to_wide(const std::string& t_str)
{
  std::wstring out;
  for (std::size_t i = 0; i < t_str.size();)
  {
    const auto c = static_cast<unsigned char>(t_str[i]);
    uint32_t cp = c;
    std::size_t len = 1;
    if (c >= 0xF0)
    {
      cp = c & 0x07;
      len = 4;
    }
    else if (c >= 0xE0)
    {
      cp = c & 0x0F;
      len = 3;
    }
    else if (c >= 0xC0)
    {
      cp = c & 0x1F;
      len = 2;
    }
    for (std::size_t k = 1; k < len && i + k < t_str.size(); ++k)
    {
      cp = (cp << 6) | (static_cast<unsigned char>(t_str[i + k]) & 0x3F);
    }
    if (cp >= 0x10000)
    {
      cp -= 0x10000;
      out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
      out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
    }
    else
    {
      out.push_back(static_cast<wchar_t>(cp));
    }
    i += len;
  }
  return out;
}
#endif

std::FILE* open_file(const std::string& t_path, const char* t_mode)
{
#ifdef _WIN32
  const std::string mode(t_mode);
  return _wfopen(utf8_to_wide(t_path).c_str(),
                 std::wstring(mode.begin(), mode.end()).c_str());
#else
  return std::fopen(t_path.c_str(), t_mode);
#endif
}

void remove_file(const std::string& t_path)
{
#ifdef _WIN32
  _wremove(utf8_to_wide(t_path).c_str());
#else
  std::remove(t_path.c_str());
#endif
}
}  // namespace

// Writes the rendered plot to t_file. Text output ends with a newline, as
// written by writeLines() before.
[[cpp11::register]] void unigd_save_(int devnum, int page, double width, double height,
                                     double zoom, std::string renderer_id,
                                     cpp11::strings file)
{
  if (file.size() != 1 || file[0] == NA_STRING)
  {
    cpp11::stop("`file` must be a single file path.");
  }
  // Before rendering: R errors must not skip the render buffer's destructor.
  const SEXP file_chr = file[0];
#ifdef _WIN32
  const std::string path = cpp11::safe[Rf_translateCharUTF8](file_chr);
#else
  const std::string path = cpp11::safe[Rf_translateChar](file_chr);
#endif

  unigd::renderers::renderer_map_entry ren;
  const auto renderer = render_page(devnum, page, width, height, zoom, renderer_id, &ren);

  const uint8_t* buf;
  size_t buf_size;
  renderer->get_data(&buf, &buf_size);

  std::FILE* f = open_file(path, "wb");
  if (!f)
  {
    cpp11::stop("Cannot open file '%s': %s", path.c_str(), std::strerror(errno));
  }
  errno = 0;
  bool ok = buf_size == 0 || std::fwrite(buf, 1, buf_size, f) == buf_size;
  if (ok && ren.info.text)
  {
    ok = std::fputc('\n', f) != EOF;
  }
  ok = (std::fclose(f) == 0) && ok;
  if (!ok)
  {
    const int err = errno;
    remove_file(path);
    cpp11::stop("Cannot write file '%s': %s", path.c_str(),
                err != 0 ? std::strerror(err) : "write error");
  }
}

[[cpp11::register]] bool unigd_remove_(int devnum, int page)
{
  auto dev = validate_unigddev(devnum);
  if (unigd::unigd_device::replay_in_progress())
  {
    stop_replaying();
  }
  return dev->plt_remove(page);
}

[[cpp11::register]] bool unigd_remove_id_(int devnum, int plot_id)
{
  auto dev = validate_unigddev(devnum);
  auto page = dev->plt_index(plot_id);
  if (page == -1)
  {
    cpp11::stop("Not a valid plot ID.");
  }
  if (unigd::unigd_device::replay_in_progress())
  {
    stop_replaying();
  }

  return dev->plt_remove(page);
}

[[cpp11::register]] cpp11::writable::list unigd_id_(int devnum, int page, int limit)
{
  auto dev = validate_unigddev(devnum);
  unigd::ex::find_results res;

  limit = std::max(limit, 0);

  res = dev->plt_query(page, limit);

  using namespace cpp11::literals;
  cpp11::writable::list state{"hsize"_nm = res.state.hsize, "upid"_nm = res.state.upid,
                              "active"_nm = res.state.active};

  cpp11::writable::list plots{static_cast<R_xlen_t>(res.ids.size())};

  for (std::size_t i = 0; i < res.ids.size(); ++i)
  {
    cpp11::writable::list p{"id"_nm = res.ids[i]};
    p.attr("class") = "unigd_pid";
    plots[i] = p;
  }

  return {"state"_nm = state, "plots"_nm = plots};
}

[[cpp11::register]] bool unigd_clear_(int devnum)
{
  auto dev = validate_unigddev(devnum);
  if (unigd::unigd_device::replay_in_progress())
  {
    stop_replaying();
  }
  return dev->plt_clear();
}

// Called by a top-level task callback (see .onLoad()).
[[cpp11::register]] void unigd_toplevel_()
{
  // R device numbers are 1-based (1 is the null device) and R allows 64 slots
  // (GE indices 0 to 63), so unigd devices use numbers 2 to 64.
  for (int devnum = 2; devnum <= 64; ++devnum)
  {
    const auto dev = unigd::unigd_device::from_device_number(devnum);
    if (dev)
    {
      dev->on_toplevel();
    }
  }
}

[[cpp11::register]] void unigd_ipc_open_()
{
  unigd::async::ipc_open();
}

[[cpp11::register]] void unigd_ipc_close_()
{
  unigd::async::ipc_close();
}
