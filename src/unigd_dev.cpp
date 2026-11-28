
#include "unigd_dev.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <memory>
#include <stdexcept>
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

  m_initialized = true;
}

void unigd_device::capture_reset_par()
{
  m_reset_par = r_graphics_par_get();
}

int unigd_device::s_select_depth = 0;
int unigd_device::s_busy_depth = 0;

// Makes this device current and restores the previously current device in
// restore() (normal path, may continue an R error) or, failing that, in the
// destructor (exception path, never throws). par() and display list replay act
// on the current device. (De)activation callbacks of all unigd devices are
// ignored meanwhile.
class unigd_device::scoped_select
{
 public:
  explicit scoped_select(unigd_device* t_dev)
  {
    const int self = GEdeviceNumber(desc2GEDesc(t_dev->own_pDevDesc()));
    m_prev = curDevice();
    s_select_depth++;
    m_active = true;
    if (self != 0 && m_prev != self)
    {
      try
      {
        cpp11::safe[selectDevice](self);
      }
      catch (...)
      {
        m_active = false;
        s_select_depth--;
        throw;
      }
      m_switched = true;
    }
  }

  void restore()
  {
    if (!m_active)
    {
      return;
    }
    m_active = false;
    s_select_depth--;
    if (m_switched)
    {
      m_switched = false;
      cpp11::safe[selectDevice](m_prev);
    }
  }

  ~scoped_select()
  {
    if (!m_active)
    {
      return;
    }
    s_select_depth--;
    if (m_switched)
    {
      try
      {
        cpp11::safe[selectDevice](m_prev);
      }
      catch (...)
      {
        // Already unwinding from another exception.
      }
    }
  }

  scoped_select(const scoped_select&) = delete;
  scoped_select& operator=(const scoped_select&) = delete;

 private:
  int m_prev{0};
  bool m_active{false};
  bool m_switched{false};
};

// Marks a replay, remove or clear in progress, so R thread tasks that arrive
// meanwhile (R may process events while it replays) are deferred instead of
// running nested. Restores `replaying` and, unless committed, the draw target
// on any exit.
class unigd_device::busy_scope
{
 public:
  explicit busy_scope(unigd_device* t_dev)
      : m_dev(t_dev), m_replaying(t_dev->replaying), m_target(t_dev->m_target)
  {
    s_busy_depth++;
  }

  ~busy_scope()
  {
    m_dev->replaying = m_replaying;
    if (!m_committed)
    {
      m_dev->m_target = m_target;
    }
    s_busy_depth--;
  }

  void commit() { m_committed = true; }

  busy_scope(const busy_scope&) = delete;
  busy_scope& operator=(const busy_scope&) = delete;

 private:
  unigd_device* m_dev;
  bool m_replaying;
  DeviceTarget m_target;
  bool m_committed{false};
};

bool unigd_device::replay_in_progress()
{
  return s_busy_depth > 0;
}

bool unigd_device::drawing_in_progress()
{
  if (m_in_mode)
  {
    return true;
  }
  pDevDesc dd = own_pDevDesc();
  if (dd == nullptr)
  {
    return false;
  }
  // grid.draw() evaluates the whole grob drawing (pushViewport(), children,
  // upViewport()) inside recordGraphics(), which keeps this FALSE throughout.
  // Between top-level graphics calls the display list matches the graphics
  // state, so replaying there is safe.
  if (desc2GEDesc(dd)->recordGraphics)
  {
    m_record_stale = false;
    return false;
  }
  return !m_record_stale;
}

void unigd_device::on_toplevel()
{
  // No drawing can be in progress between top-level tasks.
  m_in_mode = false;
  pDevDesc dd = own_pDevDesc();
  if (dd != nullptr && !desc2GEDesc(dd)->recordGraphics)
  {
    m_record_stale = true;
  }
  notify_if_pending();
}

void unigd_device::notify_if_pending()
{
  if (m_notify_pending.exchange(false) && m_client)
  {
    // Clients refetch plots when the update ID changes.
    m_data_store->touch();
    m_client->state_change(m_client_data);
  }
}

void unigd_device::notify_if_idle()
{
  if (!replay_in_progress() && !drawing_in_progress())
  {
    notify_if_pending();
  }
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
  if (m_last_font && face == m_last_face && m_last_family == family)
  {
    return *m_last_font;
  }
  auto key = std::make_pair(std::string(family), face);
  auto it = m_font_cache.find(key);
  if (it != m_font_cache.end())
  {
    m_last_family = family;
    m_last_face = face;
    m_last_font = &it->second;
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
  entry.key = entry.file + "|" + std::to_string(entry.index);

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
  m_last_family = family;
  m_last_face = face;
  m_last_font = &result.first->second;
  return result.first->second;
}

// FONT FALLBACK
// The Cairo renderers use one face per string, so text records which parts
// the main font cannot draw and which font systemfonts falls back to. The
// metrics callbacks measure those parts with the fallback font too.

namespace
{
const char* const replacement_char = "\xEF\xBF\xBD";  // U+FFFD

// Decodes the code point at t_str[t_pos]. Returns the sequence length, or 0
// for an invalid sequence (one byte to skip).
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
    return 0;
  }
  for (std::size_t k = 1; k < len; ++k)
  {
    const auto c = static_cast<unsigned char>(t_str[t_pos + k]);
    if (c < 0x80 || c > 0xBF)
    {
      return 0;
    }
    cp = (cp << 6) | (c & 0x3F);
  }
  // overlong forms, surrogates, out of range
  if ((len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
      (cp >= 0xD800 && cp <= 0xDFFF))
  {
    return 0;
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

bool is_selector_or_joiner(uint32_t t_cp)
{
  return (t_cp >= 0xFE00 && t_cp <= 0xFE0F) || (t_cp >= 0xE0100 && t_cp <= 0xE01EF) ||
         t_cp == 0x200D;
}

// Code points drawn with the preceding character: combining marks,
// variation selectors, emoji modifiers and tags, and ZWJ.
bool attaches(uint32_t t_cp)
{
  return is_selector_or_joiner(t_cp) || (t_cp >= 0x0300 && t_cp <= 0x036F) ||
         (t_cp >= 0x1AB0 && t_cp <= 0x1AFF) || (t_cp >= 0x1DC0 && t_cp <= 0x1DFF) ||
         (t_cp >= 0x20D0 && t_cp <= 0x20FF) || (t_cp >= 0xFE20 && t_cp <= 0xFE2F) ||
         (t_cp >= 0x1F3FB && t_cp <= 0x1F3FF) || (t_cp >= 0xE0020 && t_cp <= 0xE007F);
}

// Fallback font systemfonts picks for a string; empty family if that is the
// font itself or none was found.
GlyphFont query_fallback(const FontCacheEntry& t_font, const std::string& t_str)
{
  GlyphFont gf;
  const FontSettings fb =
      get_fallback(t_str.c_str(), t_font.file.c_str(), static_cast<int>(t_font.index));
  char buf[100];
  if (fb.file[0] != '\0' && (t_font.file != fb.file || t_font.index != fb.index) &&
      get_font_family(fb.file, static_cast<int>(fb.index), buf, 100))
  {
    gf.family = std::string(buf, strnlen(buf, 100));
    gf.file = fb.file;
    gf.index = fb.index;
  }
  return gf;
}
}  // namespace

// Valid UTF-8 copy of t_str: invalid bytes become U+FFFD, so measuring and
// drawing see the same characters and renderers never get invalid UTF-8.
static std::string sanitize_utf8(const char* t_str)
{
  const std::size_t n = std::strlen(t_str);
  if (std::none_of(t_str, t_str + n, [](char c) { return (c & 0x80) != 0; }))
  {
    return std::string(t_str, n);
  }
  std::string out;
  out.reserve(n + 8);
  for (std::size_t i = 0; i < n;)
  {
    uint32_t cp = 0;
    const std::size_t len = utf8_decode(t_str, n, i, &cp);
    if (len == 0)
    {
      out += replacement_char;
      ++i;
    }
    else
    {
      out.append(t_str + i, len);
      i += len;
    }
  }
  return out;
}

// Looks up which code points of the 256-wide block around t_cp the font has,
// in one call of the internal R function glyph_ids() (systemfonts'
// get_fallback() does not check the font file itself, and its C API has no
// glyph index lookup). Nothing is cached if the lookup fails.
void unigd_device::m_lookup_coverage(const FontCacheEntry& t_font, uint32_t t_cp)
{
  auto& cov = m_glyph_cache[t_font.key];
  const uint32_t first = std::max<uint32_t>(t_cp & ~0xFFu, 0x80);
  std::vector<uint32_t> cps;
  for (uint32_t cp = first; cp <= (t_cp | 0xFFu) && cp <= 0x10FFFF; ++cp)
  {
    if ((cp < 0xD800 || cp > 0xDFFF) && cov.covered.count(cp) == 0)
    {
      cps.push_back(cp);
    }
  }
  if (cps.empty())
  {
    return;
  }
  cpp11::writable::strings chars(static_cast<R_xlen_t>(cps.size()));
  for (std::size_t i = 0; i < cps.size(); ++i)
  {
    chars[static_cast<R_xlen_t>(i)] = cpp11::r_string(utf8_encode(cps[i]));
  }
  cpp11::sexp ids;
  {
    // R may run queued R thread tasks while it evaluates; they must defer
    // instead of replaying inside this graphics engine call.
    busy_scope busy(this);
    busy.commit();
    ids = cpp11::package("unigd")["glyph_ids"](chars, t_font.file,
                                               static_cast<int>(t_font.index));
  }
  if (TYPEOF(ids) != INTSXP || Rf_xlength(ids) != static_cast<R_xlen_t>(cps.size()))
  {
    return;
  }
  for (std::size_t i = 0; i < cps.size(); ++i)
  {
    cov.covered.emplace(cps[i], INTEGER(ids)[i] != 0);
  }
}

GlyphFont unigd_device::glyph_font(const FontCacheEntry& t_font, uint32_t t_cp)
{
  if (t_cp < 0x80 || t_cp > 0x10FFFF)
  {
    return {};
  }
  auto& cov = m_glyph_cache[t_font.key];
  const auto fb = cov.fallback.find(t_cp);
  if (fb != cov.fallback.end())
  {
    return fb->second;
  }
  auto it = cov.covered.find(t_cp);
  if (it == cov.covered.end())
  {
    m_lookup_coverage(t_font, t_cp);
    it = cov.covered.find(t_cp);
  }
  const bool known = it != cov.covered.end();
  if (known && it->second)
  {
    return {};
  }
  // Missing, or coverage unknown: systemfonts decides (not cached if unknown).
  GlyphFont gf = query_fallback(t_font, utf8_encode(t_cp));
  if (known)
  {
    cov.fallback.emplace(t_cp, gf);
  }
  return gf;
}

std::vector<FallbackRun> unigd_device::fallback_runs(const FontCacheEntry& t_font,
                                                     const std::string& t_str)
{
  std::vector<FallbackRun> runs;
  const std::size_t n = t_str.size();
  const char* s = t_str.c_str();
  if (std::none_of(s, s + n, [](char c) { return (c & 0x80) != 0; }))
  {
    return runs;
  }

  // clusters: byte range and code points
  struct Cluster
  {
    std::size_t begin;
    std::size_t end;
    std::vector<uint32_t> cps;
  };

  std::vector<Cluster> clusters;
  bool joined = false;  // previous code point was ZWJ
  for (std::size_t i = 0; i < n;)
  {
    uint32_t cp = 0xFFFD;
    std::size_t len = utf8_decode(s, n, i, &cp);
    if (len == 0)
    {
      len = 1;  // not reached for sanitized input
    }
    if (!clusters.empty() && (joined || attaches(cp)))
    {
      clusters.back().end = i + len;
      clusters.back().cps.push_back(cp);
    }
    else
    {
      clusters.push_back({i, i + len, {cp}});
    }
    joined = cp == 0x200D;
    i += len;
  }

  auto& cov = m_glyph_cache[t_font.key];
  for (const auto& c : clusters)
  {
    GlyphFont gf;
    if (c.cps.front() >= 0x80)
    {
      gf = glyph_font(t_font, c.cps.front());
    }
    else if (c.cps.size() > 1)
    {
      // ASCII base with marks (keycaps, tag sequences): if the font lacks any
      // attached character, the fallback for the whole sequence draws it.
      bool missing = false;
      bool known = true;
      for (std::size_t k = 1; k < c.cps.size() && !missing; ++k)
      {
        if (c.cps[k] < 0x80)
        {
          continue;
        }
        auto it = cov.covered.find(c.cps[k]);
        if (it == cov.covered.end())
        {
          m_lookup_coverage(t_font, c.cps[k]);
          it = cov.covered.find(c.cps[k]);
        }
        known = known && it != cov.covered.end();
        missing = it == cov.covered.end() || !it->second;
      }
      if (missing)
      {
        const std::string seq = t_str.substr(c.begin, c.end - c.begin);
        const auto sq = cov.sequences.find(seq);
        if (sq != cov.sequences.end())
        {
          gf = sq->second;
        }
        else
        {
          gf = query_fallback(t_font, seq);
          // Platforms may map the sequence by its (covered) first character:
          // then use the font of a missing attached character, marks first.
          for (int pass = 0; pass < 2 && gf.family.empty(); ++pass)
          {
            for (std::size_t k = 1; k < c.cps.size() && gf.family.empty(); ++k)
            {
              if (c.cps[k] >= 0x80 && is_selector_or_joiner(c.cps[k]) == (pass == 1))
              {
                gf = glyph_font(t_font, c.cps[k]);
              }
            }
          }
          if (known)
          {
            cov.sequences.emplace(seq, gf);
          }
        }
      }
    }
    if (gf.family.empty())
    {
      continue;
    }
    if (!runs.empty() && runs.back().end == c.begin && runs.back().font.file == gf.file &&
        runs.back().font.index == gf.index)
    {
      runs.back().end = c.end;
    }
    else
    {
      runs.push_back({c.begin, c.end, std::move(gf)});
    }
  }
  return runs;
}

// Width in points; parts drawn with a fallback font are measured with it.
double unigd_device::str_width(const std::string& t_str, const FontCacheEntry& t_font,
                               double t_size, const std::vector<FallbackRun>& t_runs)
{
  const auto measure = [&](const char* s, const std::string& file, unsigned int index)
  {
    double w = 0.0;
    return string_width(s, file.c_str(), static_cast<int>(index), t_size, 1e4, 1, &w) == 0
               ? w
               : 0.0;
  };
  if (t_runs.empty())
  {
    return measure(t_str.c_str(), t_font.file, t_font.index) * 72. / 1e4;
  }
  double width = 0.0;
  std::size_t pos = 0;
  for (const auto& run : t_runs)
  {
    if (run.begin > pos)
    {
      width +=
          measure(t_str.substr(pos, run.begin - pos).c_str(), t_font.file, t_font.index);
    }
    width += measure(t_str.substr(run.begin, run.end - run.begin).c_str(), run.font.file,
                     run.font.index);
    pos = run.end;
  }
  if (pos < t_str.size())
  {
    width += measure(t_str.c_str() + pos, t_font.file, t_font.index);
  }
  return width * 72. / 1e4;
}

static bool same_runs(const std::vector<FallbackRun>& t_a,
                      const std::vector<FallbackRun>& t_b)
{
  return std::equal(t_a.begin(), t_a.end(), t_b.begin(), t_b.end(),
                    [](const FallbackRun& a, const FallbackRun& b)
                    {
                      return a.begin == b.begin && a.end == b.end &&
                             a.font.file == b.font.file && a.font.index == b.font.index;
                    });
}

bool unigd_device::last_width(const std::string& t_str, const FontCacheEntry& t_font,
                              double t_size, const std::vector<FallbackRun>& t_runs,
                              double* t_width) const
{
  const auto& last = m_last_width;
  if (last.font == &t_font && last.size == t_size && last.str == t_str &&
      same_runs(last.runs, t_runs))
  {
    *t_width = last.width;
    return true;
  }
  return false;
}

// DEVICE CALLBACKS

void unigd_device::dev_activate(pDevDesc dd)
{
  if (!m_initialized || s_select_depth > 0)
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
  if (!m_initialized || s_select_depth > 0)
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
  m_in_mode = (mode == 1);
  if (m_target.is_void() || mode == 1)
  {
    return;
  }

  flush_dc_buffer(replaying);

  // During replays, clients are notified when the operation has finished, so
  // they can call back in.
  if (replaying)
  {
    return;
  }
  if (!drawing_in_progress())
  {
    m_notify_pending = false;  // covered by the notification below
  }
  if (m_client)
  {
    m_client->state_change(m_client_data);
  }
}

void unigd_device::dev_close(pDevDesc dd)
{
  debug_println("CLOSE");
  {
    const std::lock_guard<std::mutex> lock(m_waits->mutex);
    m_closing = true;
  }
  // Release API callers waiting for R thread tasks before the client is closed
  // (which may join their threads).
  m_waits->cv.notify_all();
  m_initialized = false;

  // stop accepting draw calls
  m_target.set_void();
  m_target.set_newest_index(-1);

  // shutdown client
  remove_client();

  // cleanup r session data
  m_history.clear();
}

void unigd_device::dev_onExit(pDevDesc dd)
{
  // An error interrupted drawing, mode(0) may not follow.
  m_in_mode = false;
  // The failed graphics call is not recorded on the display list, so its
  // partial primitives are dropped to keep the page consistent with replays.
  m_dc_buffer.clear();
}

void unigd_device::dev_metricInfo(int c, pGEcontext gc, double* ascent, double* descent,
                                  double* width, pDevDesc dd)
{
  if (c < 0)
  {
    c = -c;
  }

  const auto& font = resolve_font(gc->fontfamily, gc->fontface);
  const double size = gc->ps * gc->cex;
  const GlyphMetricsKey key{&font, size, c};
  const auto cached = m_metrics_cache.find(key);
  if (cached != m_metrics_cache.end())
  {
    *ascent = cached->second.ascent;
    *descent = cached->second.descent;
    *width = cached->second.width;
    return;
  }

  const auto cp = static_cast<uint32_t>(c);
  const GlyphFont gf = glyph_font(font, cp);
  const bool main = gf.family.empty();

  int error = glyph_metrics(c, main ? font.file.c_str() : gf.file.c_str(),
                            static_cast<int>(main ? font.index : gf.index), size, 1e4,
                            ascent, descent, width);
  if (error != 0)
  {
    *ascent = 0;
    *descent = 0;
    *width = 0;
    return;
  }
  double mod = 72. / 1e4;
  *ascent *= mod;
  *descent *= mod;
  *width *= mod;

  // Only once the fallback font for c is settled (see glyph_font()).
  const auto cov = m_glyph_cache.find(font.key);
  if (cp < 0x80 || cp > 0x10FFFF ||
      (cov != m_glyph_cache.end() && cov->second.covered.count(cp) != 0))
  {
    if (m_metrics_cache.size() >= 65536)
    {
      m_metrics_cache.clear();
    }
    m_metrics_cache.emplace(key, GlyphMetrics{*ascent, *descent, *width});
  }
}

double unigd_device::dev_strWidth(const char* str, pGEcontext gc, pDevDesc dd)
{
  const auto& font = resolve_font(gc->fontfamily, gc->fontface);
  const double size = gc->ps * gc->cex;
  std::string s = sanitize_utf8(str);
  auto runs = fallback_runs(font, s);
  double width;
  if (last_width(s, font, size, runs, &width))
  {
    return width;
  }
  width = str_width(s, font, size, runs);
  m_last_width = {&font, size, std::move(s), std::move(runs), width};
  return width;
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
  if (!replaying && !drawing_in_progress())
  {
    notify_if_pending();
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
  put(std::make_shared<renderers::Line>(gc_lineinfo(gc), gvertex<double>{x1, y1},
                                        gvertex<double>{x2, y2}));
}

void unigd_device::dev_text(double x, double y, const char* str, double rot, double hadj,
                            pGEcontext gc, pDevDesc dd)
{
  const auto& font = resolve_font(gc->fontfamily, gc->fontface);
  std::string s = sanitize_utf8(str);
  auto runs = fallback_runs(font, s);
  double width;
  if (!last_width(s, font, gc->ps * gc->cex, runs, &width))
  {
    width = str_width(s, font, gc->ps * gc->cex, runs);
  }
  std::vector<renderers::FontRun> font_runs;
  font_runs.reserve(runs.size());
  for (auto& run : runs)
  {
    font_runs.push_back({run.begin, run.end, std::move(run.font.family)});
  }

  put(std::make_shared<renderers::Text>(
      gc->col, gvertex<double>{x, y}, std::move(s), rot, hadj,
      renderers::TextInfo{font.weight, font.features_css, font.name, gc->cex * gc->ps,
                          is_italic(gc->fontface), width, font.generic,
                          std::move(font_runs)}));
}

void unigd_device::dev_rect(double x0, double y0, double x1, double y1, pGEcontext gc,
                            pDevDesc dd)
{
  put(std::make_shared<renderers::Rect>(gc_lineinfo(gc), gc_fill(gc),
                                        normalize_rect(x0, y0, x1, y1)));
}

void unigd_device::dev_circle(double x, double y, double r, pGEcontext gc, pDevDesc dd)
{
  put(std::make_shared<renderers::Circle>(gc_lineinfo(gc), gc_fill(gc),
                                          gvertex<double>{x, y}, r));
}

void unigd_device::dev_polygon(int n, double* x, double* y, pGEcontext gc, pDevDesc dd)
{
  std::vector<gvertex<double>> points(n);
  for (int i = 0; i < n; ++i)
  {
    points[i] = {x[i], y[i]};
  }
  put(std::make_shared<renderers::Polygon>(gc_lineinfo(gc), gc_fill(gc),
                                           std::move(points)));
}

void unigd_device::dev_polyline(int n, double* x, double* y, pGEcontext gc, pDevDesc dd)
{
  std::vector<gvertex<double>> points(n);
  for (int i = 0; i < n; ++i)
  {
    points[i] = {x[i], y[i]};
  }
  put(std::make_shared<renderers::Polyline>(gc_lineinfo(gc), std::move(points)));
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

  put(std::make_shared<renderers::Path>(gc_lineinfo(gc), gc_fill(gc), std::move(points),
                                        std::move(vnper), winding));
}

void unigd_device::dev_raster(unsigned int* raster, int w, int h, double x, double y,
                              double width, double height, double rot,
                              Rboolean interpolate, pGEcontext gc, pDevDesc dd)
{
  const double abs_height = std::fabs(height);
  const double abs_width = std::fabs(width);

  std::vector<unsigned int> vraster(raster, raster + (w * h));
  put(std::make_shared<renderers::Raster>(
      std::move(vraster), gvertex<int>{w, h},
      grect<double>{x, y - abs_height, abs_width, abs_height}, rot, interpolate));
}

// OTHER

void unigd_device::put(std::shared_ptr<renderers::DrawCall>&& t_dc)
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
  m_dc_buffer = std::vector<std::shared_ptr<unigd::renderers::DrawCall>>();
}

// index must be a normalized (absolute) page index.
bool unigd_device::plt_prerender(int index, double width, double height)
{
  pDevDesc dd = own_pDevDesc();
  if (dd == nullptr)
  {
    return false;
  }
  busy_scope busy(this);
  scoped_select select(this);

  // Pending calls belong to the current target, not to the replayed page.
  if (!m_dc_buffer.empty() && !m_target.is_void())
  {
    flush_dc_buffer(true);
  }

  debug_print("[render_page] index=%i\n", index);

  replaying = true;
  bool replayed = false;
  // An R error or interrupt in the replayed code, let through after cleanup.
  std::exception_ptr error;
  {
    // Draws into a new page at the new size; renders see the old one meanwhile.
    page_store::rewrite_scope rewrite(*m_data_store, index, {width, height});
    if (index == m_target.get_newest_index())
    {
      m_target.set_index(index);
      debug_print("    -> open page. target_index=%i\n", m_target.get_index());
      resize_device_to_page(dd);
      try
      {
        replayed = PlotHistory::replay_current(dd);  // replay active page
      }
      catch (const cpp11::unwind_exception&)
      {
        error = std::current_exception();
      }
    }
    else
    {
      debug_print("    -> old page. target_newest_index=%i\n",
                  m_target.get_newest_index());
      m_history.put_current(m_target.get_newest_index(), dd);

      m_target.set_index(index);
      resize_device_to_page(dd);
      try
      {
        replayed = m_history.play(m_target.get_index(), dd);
      }
      catch (const cpp11::unwind_exception&)
      {
        error = std::current_exception();
      }
      m_target.set_void();
      resize_device_to_page(dd);
      m_history.play(m_target.get_newest_index(), dd);  // recreate previous state
      m_target.set_index(
          m_target.get_newest_index());  // set target to open page for new draw calls
    }
    // A failed replay keeps the previous page.
    if (replayed)
    {
      rewrite.commit();
    }
  }
  if (!replayed)
  {
    // Back to the extents of the stored page. The failed replay left the
    // graphics state (e.g. base graphics' coordinate transforms) at the new
    // size; replaying the open page at its stored size restores it, so later
    // drawing is recorded in its coordinates. Its output and errors are
    // dropped: the page is complete already.
    if (index == m_target.get_newest_index())
    {
      m_target.set_void();
      resize_device_to_page(dd);
      PlotHistory::replay_current_isolated(dd);
      m_target.set_index(index);
    }
    resize_device_to_page(dd);
  }
  busy.commit();
  select.restore();
  if (error)
  {
    std::rethrow_exception(error);
  }
  return replayed;
}

bool unigd_device::plt_clear()
{
  if (m_data_store->rewriting())
  {
    throw std::runtime_error(
        "A unigd plot is being replayed, removed or cleared. Try again after it.");
  }
  bool r = false;
  {
    busy_scope busy(this);

    // Pending calls belong to a page that is gone.
    m_dc_buffer.clear();

    // clear store
    r = m_data_store->remove_all();

    // clear history
    m_history.clear();
    m_target.set_void();
    m_target.set_newest_index(-1);
    busy.commit();

    if (m_reset_par.size() != 0 && own_pDevDesc() != nullptr)
    {
      scoped_select select(this);
      const auto par = cpp11::package("graphics")["par"];
      par(m_reset_par);
      select.restore();
    }
  }

  // Outside busy_scope, so the client may call back in.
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
  if (m_data_store->rewriting())
  {
    throw std::runtime_error(
        "A unigd plot is being replayed, removed or cleared. Try again after it.");
  }

  {
    busy_scope busy(this);
    const int newest = m_target.get_newest_index();
    const bool replay = (index == newest && index > 0);
    // Set up the rewrite of the page before last first: it can fail (a
    // rewrite in progress), and nothing has changed yet then.
    std::unique_ptr<page_store::rewrite_scope> rewrite;
    if (replay)
    {
      rewrite.reset(new page_store::rewrite_scope(*m_data_store, newest - 1,
                                                  m_data_store->size(newest - 1)));
    }

    // remove from store
    if (!m_data_store->remove(index, false))
    {
      return false;
    }

    // remove from history
    debug_print("[hist_remove] index = %i\n", index);
    m_history.remove(index);

    // Set the final target first, so it holds even if the replay below fails.
    if (index == newest)
    {
      // Pending calls belong to the removed page.
      m_dc_buffer.clear();
      if (replay)
      {
        m_target.set_index(newest - 1);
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
    busy.commit();

    if (replay)
    {
      debug_print("   -> last removed replay new last\n");
      scoped_select select(this);
      replaying = true;
      resize_device_to_page(dd);
      // recreate state of the element before last
      if (m_history.play(newest - 1, dd))
      {
        rewrite->commit();
      }
      select.restore();
    }
  }

  // Outside busy_scope, so the client may call back in.
  if (m_client)
  {
    m_client->state_change(m_client_data);
  }

  return true;
}

bool unigd_device::plt_render(int index, double width, double height,
                              renderers::render_target* t_renderer, double t_scale,
                              bool* t_replay_failed)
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
  if (m_data_store->rewriting())
  {
    // Called from code that a replay of this device runs.
    throw std::runtime_error(
        "A unigd plot is being replayed, removed or cleared. Try again after it.");
  }
  // Do not replay again what failed at this size since the plot last changed.
  const auto ids = m_data_store->query(*index_norm, 1).ids;
  const auto upid = m_data_store->state().upid;
  if (m_failed_replay && !ids.empty() && m_failed_replay->id == ids[0] &&
      m_failed_replay->upid == upid && m_failed_replay->width == width &&
      m_failed_replay->height == height)
  {
    if (t_replay_failed)
    {
      *t_replay_failed = true;
    }
    return false;
  }
  debug_println("graphics engine rerender");
  bool replayed = false;
  try
  {
    replayed = plt_prerender(*index_norm, width, height);
  }
  catch (...)
  {
    if (!ids.empty())
    {
      m_failed_replay = failed_replay{ids[0], upid, width, height};
    }
    throw;
  }
  if (!replayed)
  {
    if (!ids.empty())
    {
      m_failed_replay = failed_replay{ids[0], upid, width, height};
    }
    if (t_replay_failed)
    {
      *t_replay_failed = true;
    }
    return false;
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

namespace
{
template <typename T, typename F, typename D>
struct protected_call
{
  F* fun;
  D* dev;
  std::experimental::optional<T> result;
  bool failed;
};

template <typename T, typename F, typename D>
void protected_call_body(void* t_data)
{
  auto* call = static_cast<protected_call<T, F, D>*>(t_data);
  SEXP token = nullptr;
  try
  {
    call->result = (*call->fun)(call->dev);
  }
  catch (const cpp11::unwind_exception& e)
  {
    token = e.token;
  }
  catch (const std::exception& e)
  {
    REprintf("Error in unigd: %s\n", e.what());
    call->failed = true;
  }
  catch (...)
  {
    REprintf("Error in unigd: unknown C++ exception\n");
    call->failed = true;
  }
  if (token != nullptr)
  {
    // Finish the R error's unwind; it ends at R_ToplevelExec(), which has
    // already printed the error message.
    R_ContinueUnwind(token);
  }
}

template <typename T>
struct task_result
{
  explicit task_result(T t_value) : value(t_value) {}

  bool started{false};    // the task began running t_fun
  bool cancelled{false};  // the caller gave up before it started
  bool done{false};
  bool retry{false};
  T value;
};

// Completes a task_result exactly once: explicitly when the task ran, or with
// failure when the task is destroyed without running (e.g. dropped by
// ipc_close()).
template <typename T, typename WaitSet>
class task_completion
{
 public:
  task_completion(std::shared_ptr<WaitSet> t_waits,
                  std::shared_ptr<task_result<T>> t_result, T t_fail)
      : m_waits(std::move(t_waits)), m_result(std::move(t_result)), m_fail(t_fail)
  {
  }

  task_completion(task_completion&& t_other) noexcept
      : m_waits(std::move(t_other.m_waits))
      , m_result(std::move(t_other.m_result))
      , m_fail(t_other.m_fail)
  {
  }

  task_completion(const task_completion&) = delete;
  task_completion& operator=(const task_completion&) = delete;
  task_completion& operator=(task_completion&&) = delete;

  ~task_completion() { finish(m_fail, false); }

  // Marks the task started, unless the caller has given up on it.
  bool start()
  {
    {
      const std::lock_guard<std::mutex> lock(m_waits->mutex);
      if (m_result->cancelled)
      {
        return false;
      }
      m_result->started = true;
    }
    m_waits->cv.notify_all();
    return true;
  }

  void finish(T t_value, bool t_retry)
  {
    if (!m_result)
    {
      return;
    }
    {
      const std::lock_guard<std::mutex> lock(m_waits->mutex);
      m_result->value = t_value;
      m_result->retry = t_retry;
      m_result->done = true;
    }
    m_waits->cv.notify_all();
    m_result.reset();
    m_waits.reset();
  }

 private:
  std::shared_ptr<WaitSet> m_waits;
  std::shared_ptr<task_result<T>> m_result;
  T m_fail;
};
}  // namespace

template <typename T, typename F>
std::experimental::optional<T> unigd_device::run_protected(F& t_fun, T t_fail)
{
  protected_call<T, F, unigd_device> call{&t_fun, this, {}, false};
  if (!R_ToplevelExec(&protected_call_body<T, F, unigd_device>, &call) || call.failed)
  {
    return t_fail;
  }
  return call.result;
}

template <typename T, typename F>
T unigd_device::run_on_r_thread(F t_fun, T t_fail,
                                std::experimental::optional<r_wait> t_wait, bool* t_busy)
{
  if (m_closing)
  {
    return t_fail;
  }
  if (async::is_r_thread())
  {
    // Can not wait for ourselves: give up if the task can not run now.
    const auto result = run_protected(t_fun, t_fail);
    if (!result)
    {
      *t_busy = true;
      if (t_wait && t_wait->queue)
      {
        m_notify_pending = true;
      }
      return t_fail;
    }
    return *result;
  }
  if (t_wait && !t_wait->queue)
  {
    *t_busy = true;
    return t_fail;
  }

  // With t_wait, only the wait for an attempt to start is bounded: R may not
  // process events for a long time (a long computation, or an event loop that
  // does not run input handlers, like Rserve's). A started call runs to
  // completion; giving up on it would waste the work, and the client would
  // ask again.
  // Calls that stay deferred (e.g. a long drawing loop) give up: with t_wait
  // at its deadline, without 10 s after the first deferral.
  std::experimental::optional<std::chrono::steady_clock::time_point> defer_deadline;
  if (t_wait)
  {
    defer_deadline = t_wait->deadline;
  }
  const auto give_up = [&]()
  {
    m_notify_pending = true;
    if (t_wait)
    {
      *t_busy = true;
    }
    return t_fail;
  };
  for (;;)
  {
    auto result = std::make_shared<task_result<T>>(t_fail);
    auto self = std::static_pointer_cast<unigd_device>(this->shared_from_this());
    async::r_thread(
        [self = std::move(self),
         completion = task_completion<T, wait_set>(m_waits, result, t_fail), t_fun,
         t_fail]() mutable
        {
          // Release the reference here, so the device is never destroyed off the
          // R thread.
          const auto dev = std::move(self);
          // A task that runs after the device started closing does nothing.
          if (dev->m_closing)
          {
            completion.finish(t_fail, false);
            return;
          }
          if (!completion.start())
          {
            // The caller gave up because R was busy; R runs tasks again now.
            dev->notify_if_idle();
            return;
          }
          const auto value = dev->run_protected(t_fun, t_fail);
          if (value)
          {
            completion.finish(*value, false);
          }
          else
          {
            completion.finish(t_fail, true);
          }
          dev->notify_if_idle();
        });

    // dev_close() wakes this up, so dev.off() can join this thread even while
    // the task is still queued or running.
    std::unique_lock<std::mutex> lock(m_waits->mutex);
    const auto started = [&]
    {
      return result->started || result->done || m_closing;
    };
    if (t_wait)
    {
      if (!m_waits->cv.wait_until(lock, t_wait->deadline, started))
      {
        result->cancelled = true;
        return give_up();
      }
    }
    m_waits->cv.wait(lock, [&] { return result->done || m_closing.load(); });
    if (!result->done)
    {
      return t_fail;
    }
    if (!result->retry)
    {
      return result->value;
    }
    // R can not run the call now (replay or drawing in progress): queue it
    // again shortly.
    if (!defer_deadline)
    {
      defer_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    }
    if (m_waits->cv.wait_for(lock, std::chrono::milliseconds(20),
                             [&] { return m_closing.load(); }))
    {
      return t_fail;
    }
    if (std::chrono::steady_clock::now() >= *defer_deadline)
    {
      return give_up();
    }
  }
}

namespace
{
UNIGD_CALL_STATUS call_status(bool t_ok, bool t_busy)
{
  return t_busy ? UNIGD_CALL_BUSY : (t_ok ? UNIGD_CALL_OK : UNIGD_CALL_FAILED);
}
}  // namespace

std::experimental::optional<unigd_device::r_wait> unigd_device::to_r_wait(
    std::experimental::optional<std::chrono::milliseconds> t_wait)
{
  if (!t_wait)
  {
    return std::experimental::nullopt;
  }
  return r_wait{std::chrono::steady_clock::now() + *t_wait, t_wait->count() > 0};
}

UNIGD_CALL_STATUS unigd_device::api_remove(
    ex::plot_id_t t_id, std::experimental::optional<std::chrono::milliseconds> t_wait)
{
  try
  {
    bool busy = false;
    const bool ok = run_on_r_thread(
        [t_id](unigd_device* dev) -> std::experimental::optional<bool>
        {
          if (replay_in_progress() || dev->drawing_in_progress())
          {
            return std::experimental::nullopt;
          }
          const auto index = dev->resolve_plot_id(t_id);
          return index && dev->plt_remove(*index);
        },
        false, to_r_wait(t_wait), &busy);
    return call_status(ok, busy);
  }
  catch (...)
  {
  }
  return UNIGD_CALL_FAILED;
}

UNIGD_CALL_STATUS unigd_device::api_clear(
    std::experimental::optional<std::chrono::milliseconds> t_wait)
{
  try
  {
    bool busy = false;
    const bool ok = run_on_r_thread(
        [](unigd_device* dev) -> std::experimental::optional<bool>
        {
          if (replay_in_progress() || dev->drawing_in_progress())
          {
            return std::experimental::nullopt;
          }
          return dev->plt_clear();
        },
        false, to_r_wait(t_wait), &busy);
    return call_status(ok, busy);
  }
  catch (...)
  {
  }
  return UNIGD_CALL_FAILED;
}

std::unique_ptr<ex::render_data> unigd_device::api_render(
    ex::renderer_id_t t_renderer_id, ex::plot_id_t t_plot_id, double t_width,
    double t_height, double t_scale,
    std::experimental::optional<std::chrono::milliseconds> t_wait,
    UNIGD_CALL_STATUS* t_status)
{
  *t_status = UNIGD_CALL_FAILED;
  try
  {
    // One deadline for the wait for R to start the request, also across
    // deferrals (see run_on_r_thread).
    const auto wait = to_r_wait(t_wait);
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

    // Renders the last complete stored page if it has t_size (0: its stored
    // size). Never waits for R: a replay in progress builds a new page.
    const auto render_stored = [&](gvertex<double> t_size)
    {
      return (t_plot_id == ex::plot_id_newest)
                 ? m_data_store->render_if_size(-1, renderer->get(), t_scale, t_size)
                 : m_data_store->render_id_if_size(t_plot_id, renderer->get(), t_scale,
                                                   t_size);
    };

    switch (render_stored({t_width, t_height}))
    {
      case page_store::render_status::rendered:
        *t_status = UNIGD_CALL_OK;
        return std::move(*renderer);
      // A failed render is not retried: a replay would fail the same way.
      case page_store::render_status::failed:
      case page_store::render_status::missing:
        return nullptr;
      case page_store::render_status::size_mismatch:
        break;
    }

    bool busy = false;
    const bool ok = run_on_r_thread(
        [renderer, t_plot_id, t_width, t_height,
         t_scale](unigd_device* dev) -> std::experimental::optional<bool>
        {
          if (replay_in_progress())
          {
            return std::experimental::nullopt;
          }
          const auto index = dev->resolve_plot_id(t_plot_id);
          if (!index)
          {
            return false;
          }
          if (dev->drawing_in_progress())
          {
            // Replaying now would reset graphics state (e.g. grid's
            // viewport tree) under the running code. Serve the stored page
            // at its current size and notify the client when the drawing
            // has finished, so it asks again.
            dev->m_notify_pending = true;
            return dev->m_data_store->render(*index, renderer->get(), t_scale);
          }
          return dev->plt_render(*index, t_width, t_height, renderer->get(), t_scale);
        },
        false, wait, &busy);
    if (busy)
    {
      *t_status = UNIGD_CALL_BUSY;
      // A wait of 0 only asks; the calls without a wait never fall back.
      if (!wait || !wait->queue || m_closing)
      {
        return nullptr;
      }
      // The task was cancelled before it started, so it never touches the
      // renderer.
      if (render_stored({0, 0}) != page_store::render_status::rendered)
      {
        *t_status = UNIGD_CALL_FAILED;
        return nullptr;
      }
      return std::move(*renderer);
    }
    if (!ok)
    {
      return nullptr;
    }
    // The task has finished with the renderer. Kept even if the device has
    // started closing meanwhile.
    *t_status = UNIGD_CALL_OK;
    return std::move(*renderer);
  }
  catch (...)
  {
  }
  *t_status = UNIGD_CALL_FAILED;
  return nullptr;
}

}  // namespace unigd
