
#include "unigd_dev.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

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

// CSS generic family for the R base families.
static const char* generic_family(const char* family)
{
  if (std::strcmp(family, "sans") == 0)
  {
    return "sans-serif";
  }
  if (std::strcmp(family, "serif") == 0)
  {
    return "serif";
  }
  if (std::strcmp(family, "mono") == 0)
  {
    return "monospace";
  }
  return "";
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

  m_reset_par = t_params.reset_par ? r_graphics_par_get() : cpp11::list();

  m_initialized = true;
}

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

  std::string system_alias;
  if (system_aliases[norm] != R_NilValue)
  {
    cpp11::sexp sys = system_aliases[norm];
    if (TYPEOF(sys) == STRSXP && Rf_length(sys) == 1)
    {
      system_alias = cpp11::as_cpp<std::string>(sys);
    }
  }

  // Resolve font file: user alias file > system alias > family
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
    font = locate_font_with_features(system_alias.empty() ? norm : system_alias.c_str(),
                                     is_italic(face), is_bold(face));
  }

  FontCacheEntry entry;
  entry.file = font.file;
  entry.index = font.index;
  entry.weight = get_font_weight(font.file, font.index);
  entry.generic = generic_family(norm);

  // Output name, so viewers draw the font the metrics came from:
  // user alias name > font file family > system alias > family
  entry.name = lookup_user_alias(norm, user_aliases, face, "name");
  if (entry.name == norm)
  {
    entry.name.clear();  // plain file alias, no explicit name
  }
  if (entry.name.empty())
  {
    char buf[100];
    if (get_font_family(font.file, font.index, buf, 100))
    {
      entry.name = std::string(buf, strnlen(buf, 100));
    }
  }
  if (entry.name.empty())
  {
    entry.name = system_alias.empty() ? norm : system_alias;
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

// FONT FALLBACK
// The Cairo renderers use one face per string, so text records which parts
// the main font cannot draw and which font systemfonts falls back to. The
// metrics callbacks measure those parts with the fallback font too.

namespace
{
// Font that draws a character; empty family means the main font.
struct GlyphFont
{
  std::string family;
  std::string file;
  unsigned int index{0};
};

struct FallbackRun
{
  std::size_t begin;
  std::size_t end;
  const GlyphFont* font;
};

// Decodes the code point at t_str[t_pos]; invalid sequences count as one
// byte (U+FFFD). Returns the sequence length.
std::size_t utf8_decode(const char* t_str, std::size_t t_n, std::size_t t_pos,
                        uint32_t* t_cp)
{
  const auto lead = static_cast<unsigned char>(t_str[t_pos]);
  std::size_t len = 0;
  uint32_t cp = 0;
  if (lead < 0x80)
  {
    *t_cp = lead;
    return 1;
  }
  if (lead >= 0xC2 && lead <= 0xDF)
  {
    len = 2;
    cp = lead & 0x1F;
  }
  else if (lead >= 0xE0 && lead <= 0xEF)
  {
    len = 3;
    cp = lead & 0x0F;
  }
  else if (lead >= 0xF0 && lead <= 0xF4)
  {
    len = 4;
    cp = lead & 0x07;
  }
  if (len == 0 || t_pos + len > t_n)
  {
    *t_cp = 0xFFFD;
    return 1;
  }
  for (std::size_t k = 1; k < len; ++k)
  {
    const auto c = static_cast<unsigned char>(t_str[t_pos + k]);
    if (c < 0x80 || c > 0xBF)
    {
      *t_cp = 0xFFFD;
      return 1;
    }
    cp = (cp << 6) | (c & 0x3F);
  }
  // overlong forms, surrogates, out of range
  if ((len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
      (cp >= 0xD800 && cp <= 0xDFFF))
  {
    *t_cp = 0xFFFD;
    return 1;
  }
  *t_cp = cp;
  return len;
}

std::string utf8_encode(uint32_t t_cp)
{
  std::string s;
  if (t_cp < 0x80)
  {
    s.push_back(static_cast<char>(t_cp));
  }
  else if (t_cp < 0x800)
  {
    s.push_back(static_cast<char>(0xC0 | (t_cp >> 6)));
    s.push_back(static_cast<char>(0x80 | (t_cp & 0x3F)));
  }
  else if (t_cp < 0x10000)
  {
    s.push_back(static_cast<char>(0xE0 | (t_cp >> 12)));
    s.push_back(static_cast<char>(0x80 | ((t_cp >> 6) & 0x3F)));
    s.push_back(static_cast<char>(0x80 | (t_cp & 0x3F)));
  }
  else
  {
    s.push_back(static_cast<char>(0xF0 | (t_cp >> 18)));
    s.push_back(static_cast<char>(0x80 | ((t_cp >> 12) & 0x3F)));
    s.push_back(static_cast<char>(0x80 | ((t_cp >> 6) & 0x3F)));
    s.push_back(static_cast<char>(0x80 | (t_cp & 0x3F)));
  }
  return s;
}

// Code points drawn with the preceding character: combining marks,
// variation selectors, emoji modifiers and tags, and ZWJ.
bool attaches(uint32_t t_cp)
{
  return (t_cp >= 0x0300 && t_cp <= 0x036F) || (t_cp >= 0x1AB0 && t_cp <= 0x1AFF) ||
         (t_cp >= 0x1DC0 && t_cp <= 0x1DFF) || (t_cp >= 0x20D0 && t_cp <= 0x20FF) ||
         (t_cp >= 0xFE00 && t_cp <= 0xFE0F) || (t_cp >= 0xFE20 && t_cp <= 0xFE2F) ||
         t_cp == 0x200D || (t_cp >= 0x1F3FB && t_cp <= 0x1F3FF) ||
         (t_cp >= 0xE0020 && t_cp <= 0xE007F) || (t_cp >= 0xE0100 && t_cp <= 0xE01EF);
}

const GlyphFont main_font{};

// Per main font: code point -> font that draws it.
std::unordered_map<std::string, std::unordered_map<uint32_t, GlyphFont>> glyph_font_cache;

std::unordered_map<uint32_t, GlyphFont>& glyph_fonts_of(const FontCacheEntry& t_font)
{
  return glyph_font_cache[t_font.file + '\n' + std::to_string(t_font.index)];
}

// Looks up the fonts of code points not in the cache yet. Coverage of the
// main font is checked first (systemfonts' get_fallback asks the platform
// for a font by family name and does not check the font file itself).
void resolve_glyph_fonts(const FontCacheEntry& t_font, std::vector<uint32_t> t_cps)
{
  auto& cache = glyph_fonts_of(t_font);
  std::sort(t_cps.begin(), t_cps.end());
  t_cps.erase(std::unique(t_cps.begin(), t_cps.end()), t_cps.end());
  t_cps.erase(std::remove_if(t_cps.begin(), t_cps.end(),
                             [&](uint32_t cp) { return cache.count(cp) > 0; }),
              t_cps.end());
  if (t_cps.empty())
  {
    return;
  }

  cpp11::writable::strings chars(static_cast<R_xlen_t>(t_cps.size()));
  for (std::size_t i = 0; i < t_cps.size(); ++i)
  {
    chars[static_cast<R_xlen_t>(i)] = cpp11::r_string(utf8_encode(t_cps[i]));
  }
  // NULL if the lookup failed: then the main font draws everything
  const cpp11::sexp ids = cpp11::package("unigd")["glyph_ids"](
      chars, t_font.file, static_cast<int>(t_font.index));
  const bool known =
      TYPEOF(ids) == INTSXP && Rf_xlength(ids) == static_cast<R_xlen_t>(t_cps.size());

  for (std::size_t i = 0; i < t_cps.size(); ++i)
  {
    GlyphFont gf;
    if (known && INTEGER(ids)[i] == 0)
    {
      const FontSettings fb =
          get_fallback(utf8_encode(t_cps[i]).c_str(), t_font.file.c_str(),
                       static_cast<int>(t_font.index));
      char buf[100];
      if (fb.file[0] != '\0' && (t_font.file != fb.file || t_font.index != fb.index) &&
          get_font_family(fb.file, static_cast<int>(fb.index), buf, 100))
      {
        gf.family = std::string(buf, strnlen(buf, 100));
        gf.file = fb.file;
        gf.index = fb.index;
      }
    }
    cache.emplace(t_cps[i], std::move(gf));
  }
}

const GlyphFont& glyph_font(const FontCacheEntry& t_font, uint32_t t_cp)
{
  if (t_cp < 0x80)
  {
    return main_font;
  }
  auto& cache = glyph_fonts_of(t_font);
  auto it = cache.find(t_cp);
  if (it == cache.end())
  {
    resolve_glyph_fonts(t_font, {t_cp});
    it = cache.find(t_cp);
  }
  return it->second;
}

// Byte ranges of a UTF-8 string that need a fallback font. ASCII is assumed
// to be covered by the main font.
std::vector<FallbackRun> fallback_runs(const FontCacheEntry& t_font, const char* t_str)
{
  std::vector<FallbackRun> runs;
  const std::size_t n = std::strlen(t_str);
  if (std::none_of(t_str, t_str + n, [](char c) { return (c & 0x80) != 0; }))
  {
    return runs;
  }

  // clusters: byte range and base code point
  struct Cluster
  {
    std::size_t begin;
    std::size_t end;
    uint32_t base;
  };

  std::vector<Cluster> clusters;
  std::vector<uint32_t> bases;
  bool joined = false;  // previous code point was ZWJ
  for (std::size_t i = 0; i < n;)
  {
    uint32_t cp = 0;
    const std::size_t len = utf8_decode(t_str, n, i, &cp);
    if (!clusters.empty() && (joined || attaches(cp)))
    {
      clusters.back().end = i + len;
    }
    else
    {
      clusters.push_back({i, i + len, cp});
      if (cp >= 0x80)
      {
        bases.push_back(cp);
      }
    }
    joined = cp == 0x200D;
    i += len;
  }
  resolve_glyph_fonts(t_font, bases);

  for (const auto& c : clusters)
  {
    const GlyphFont& gf = glyph_font(t_font, c.base);
    if (gf.family.empty())
    {
      continue;
    }
    if (!runs.empty() && runs.back().end == c.begin &&
        runs.back().font->file == gf.file && runs.back().font->index == gf.index)
    {
      runs.back().end = c.end;
    }
    else
    {
      runs.push_back({c.begin, c.end, &gf});
    }
  }
  return runs;
}
}  // namespace

// DEVICE CALLBACKS

void unigd_device::dev_activate(pDevDesc dd)
{
  if (!m_initialized)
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
  if (!m_initialized)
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

  // flush buffer
  m_data_store->add_dc(m_target.get_index(), std::move(m_dc_buffer), replaying);
  m_dc_buffer =
      std::vector<std::unique_ptr<unigd::renderers::DrawCall>>();  // reinitialize

  if (m_client)
  {
    m_client->state_change(m_client_data);
  }
}

void unigd_device::dev_close(pDevDesc dd)
{
  debug_println("CLOSE");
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
  const GlyphFont& gf = glyph_font(font, static_cast<uint32_t>(c));
  const std::string& file = gf.family.empty() ? font.file : gf.file;
  const unsigned int index = gf.family.empty() ? font.index : gf.index;

  int error = glyph_metrics(c, file.c_str(), index, gc->ps * gc->cex, 1e4, ascent,
                            descent, width);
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
  const double size = gc->ps * gc->cex;
  const auto measure = [&](const char* s, const std::string& file, unsigned int index)
  {
    double w = 0.0;
    return string_width(s, file.c_str(), index, size, 1e4, 1, &w) == 0 ? w : 0.0;
  };

  const auto runs = fallback_runs(font, str);
  if (runs.empty())
  {
    return measure(str, font.file, font.index) * 72. / 1e4;
  }
  // Parts drawn with a fallback font are measured with it.
  const std::string s(str);
  double width = 0.0;
  std::size_t pos = 0;
  for (const auto& run : runs)
  {
    if (run.begin > pos)
    {
      width += measure(s.substr(pos, run.begin - pos).c_str(), font.file, font.index);
    }
    width += measure(s.substr(run.begin, run.end - run.begin).c_str(), run.font->file,
                     run.font->index);
    pos = run.end;
  }
  if (pos < s.size())
  {
    width += measure(s.substr(pos).c_str(), font.file, font.index);
  }
  return width * 72. / 1e4;
}

void unigd_device::dev_clip(double x0, double x1, double y0, double y1, pDevDesc dd)
{
  if (m_target.is_void())
  {
    return;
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
  std::vector<renderers::FontRun> runs;
  for (const auto& run : fallback_runs(font, str))
  {
    runs.push_back({run.begin, run.end, run.font->family});
  }

  put(std::make_unique<renderers::Text>(
      gc->col, gvertex<double>{x, y}, str, rot, hadj,
      renderers::TextInfo{font.weight, font.features_css, font.name, gc->cex * gc->ps,
                          is_italic(gc->fontface), dev_strWidth(str, gc, dd),
                          font.generic, std::move(runs)}));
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

  // debug_println("DC put");
  m_dc_buffer.emplace_back(std::move(t_dc));
  // m_data_store->add_dc(m_target.get_index(), dc, replaying);
}

void unigd_device::plt_prerender(int index, double width, double height)
{
  if (index == -1)
  {
    index = m_target.get_newest_index();
  }

  pDevDesc dd = get_active_pDevDesc();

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

  if (m_reset_par.size() != 0)
  {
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
  if (index == -1)
  {
    index = m_target.get_newest_index();
  }

  // remove from store
  bool r = m_data_store->remove(index, false);

  // remove from history

  pDevDesc dd = get_active_pDevDesc();

  debug_print("[hist_remove] index = %i\n", index);
  replaying = true;
  m_history.remove(index);
  if (index == m_target.get_newest_index() && index > 0)
  {
    debug_print("   -> last removed replay new last\n");
    m_target.set_index(m_target.get_newest_index() - 1);
    resize_device_to_page(dd);
    m_history.play(m_target.get_newest_index() - 1,
                   dd);  // recreate state of the element before last element
  }
  m_target.set_newest_index(m_target.get_newest_index() - 1);
  replaying = false;

  if (m_client)
  {
    m_client->state_change(m_client_data);
  }

  return r;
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
  const auto status =
      m_data_store->render_if_size(*index_norm, t_renderer, t_scale, {width, height});
  if (status != page_store::render_status::size_mismatch)
  {
    return status == page_store::render_status::rendered;
  }
  debug_println("graphics engine rerender");
  plt_prerender(*index_norm, width, height);
  debug_println("render");
  return m_data_store->render(*index_norm, t_renderer, t_scale);
}

int unigd_device::plt_index(int32_t id)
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

bool unigd_device::api_remove(int32_t id)
{
  const auto plot_idx = plt_index(id);
  try
  {
    return async::r_thread([&]() { return plt_remove(plot_idx); }).get();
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
    return async::r_thread([&]() { return plt_clear(); }).get();
  }
  catch (...)
  {
  }
  return false;
}

std::unique_ptr<ex::render_data> unigd_device::api_render(ex::renderer_id_t t_renderer_id,
                                                          int32_t t_plot_id,
                                                          double t_width, double t_height,
                                                          double t_scale)
{
  const auto plot_idx = plt_index(t_plot_id);

  renderers::renderer_map_entry ren;
  auto fi_renderer = renderers::find(t_renderer_id, &ren);
  if (!fi_renderer)
  {
    return nullptr;
  }

  auto renderer = ren.generator();
  const auto status = m_data_store->render_if_size(plot_idx, renderer.get(), t_scale,
                                                   {t_width, t_height});
  if (status == page_store::render_status::failed ||
      status == page_store::render_status::missing)
  {
    return nullptr;
  }
  if (status == page_store::render_status::size_mismatch)
  {
    if (!async::r_thread(
             [&]()
             { return plt_render(plot_idx, t_width, t_height, renderer.get(), t_scale); })
             .get())
    {
      return nullptr;
    }
  }
  return std::move(renderer);
}

}  // namespace unigd
