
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
#include <unordered_set>
#include <vector>

#include <cpp11/as.hpp>
#include <cpp11/doubles.hpp>
#include <cpp11/function.hpp>
#include <cpp11/list.hpp>
#include <cpp11/strings.hpp>
#include <fmt/format.h>
#include <systemfonts.h>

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

unigd_device::unigd_device(const device_params& t_params)
    : generic_dev(t_params.width, t_params.height, t_params.pointsize, t_params.bg)
    , system_aliases(cpp11::as_cpp<cpp11::list>(t_params.aliases["system"]))
    , user_aliases(cpp11::as_cpp<cpp11::list>(t_params.aliases["user"]))
    , m_history()
    , m_extra_css(t_params.extra_css.empty()
                      ? nullptr
                      : std::make_shared<const std::string>(t_params.extra_css))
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
  if (m_in_mode || m_tile != nullptr || m_recording_path)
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
bool unigd_device::str_width(const std::string& t_str, const FontCacheEntry& t_font,
                             double t_size, const std::vector<FallbackRun>& t_runs,
                             double* t_width)
{
  bool ok = true;
  const auto measure = [&](const char* s, const std::string& file, unsigned int index)
  {
    double w = 0.0;
    if (string_width(s, file.c_str(), static_cast<int>(index), t_size, 1e4, 1, &w) != 0)
    {
      ok = false;
      return 0.0;
    }
    return w;
  };
  if (t_runs.empty())
  {
    *t_width = measure(t_str.c_str(), t_font.file, t_font.index) * 72. / 1e4;
    return ok;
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
  *t_width = width * 72. / 1e4;
  return ok;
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

static std::size_t width_hash(const FontCacheEntry* t_font, double t_size,
                              std::string_view t_str)
{
  std::size_t h = std::hash<const void*>()(t_font);
  h ^= std::hash<double>()(t_size) + 0x9e3779b9 + (h << 6) + (h >> 2);
  h ^= std::hash<std::string_view>()(t_str) + 0x9e3779b9 + (h << 6) + (h >> 2);
  return h;
}

static std::size_t runs_bytes(const std::vector<FallbackRun>& t_runs)
{
  std::size_t n = 0;
  for (const auto& run : t_runs)
  {
    n += sizeof(FallbackRun) + run.font.family.size() + run.font.file.size();
  }
  return n;
}

double unigd_device::cached_width(const std::string& t_str, const FontCacheEntry& t_font,
                                  double t_size, const std::vector<FallbackRun>& t_runs)
{
  // Longer strings are not cached.
  constexpr std::size_t max_str = std::size_t{64} << 10;
  constexpr std::size_t max_entries = 65536;
  constexpr std::size_t max_bytes = std::size_t{4} << 20;
  constexpr std::size_t entry_overhead = sizeof(CachedWidth) + 64;

  const bool cacheable = std::isfinite(t_size) && t_str.size() <= max_str;
  const std::size_t hash = cacheable ? width_hash(&t_font, t_size, t_str) : 0;
  std::vector<CachedWidth>* bucket = nullptr;
  CachedWidth* cached = nullptr;
  if (cacheable)
  {
    const auto it = m_width_cache.find(hash);
    if (it != m_width_cache.end())
    {
      bucket = &it->second;
      for (auto& entry : *bucket)
      {
        if (entry.font == &t_font && entry.size == t_size && entry.str == t_str)
        {
          cached = &entry;
          break;
        }
      }
    }
  }
  if (cached != nullptr && same_runs(cached->runs, t_runs))
  {
    return cached->width;
  }
  auto& last = m_last_width;
  if (last.font == &t_font && last.size == t_size && last.str == t_str &&
      same_runs(last.runs, t_runs))
  {
    return last.width;
  }

  double width = 0.0;
  const bool ok = str_width(t_str, t_font, t_size, t_runs, &width);
  const std::size_t bytes = entry_overhead + t_str.size() + runs_bytes(t_runs);
  if (cached != nullptr)
  {
    // Stale fallback runs.
    m_width_cache_bytes -= entry_overhead + cached->str.size() + runs_bytes(cached->runs);
    --m_width_cache_entries;
    bucket->erase(bucket->begin() + (cached - bucket->data()));
  }
  // Failed measurements are not cached (systemfonts may succeed next time), and
  // what the cache skips is kept for the next call only.
  if (!ok || !cacheable || bytes > max_bytes)
  {
    m_last_width = {&t_font, t_size, t_str, t_runs, width};
    return width;
  }
  if (m_width_cache_entries >= max_entries || m_width_cache_bytes + bytes > max_bytes)
  {
    m_width_cache.clear();
    m_width_cache_entries = 0;
    m_width_cache_bytes = 0;
  }
  m_width_cache[hash].push_back({&t_font, t_size, t_str, t_runs, width});
  ++m_width_cache_entries;
  m_width_cache_bytes += bytes;
  return width;
}

// DEVICE CALLBACKS

void unigd_device::dev_activate(pDevDesc dd)
{
  if (!m_initialized || s_select_depth > 0)
  {
    return;
  }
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
  m_data_store->set_device_active(false);
  if (m_client)
  {
    m_client->state_change(m_client_data);
  }
}

void unigd_device::dev_mode(int mode, pDevDesc dd)
{
  m_in_mode = (mode == 1);
  // Drawing of a tile, mask, group or path stays in its buffer until it is
  // complete.
  if (m_target.is_void() || mode == 1 || m_tile != nullptr || m_recording_path)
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
  m_patterns.clear();
  m_clip_paths.clear();
  m_masks.clear();
  m_mask.reset();
  m_groups.clear();
}

void unigd_device::dev_onExit(pDevDesc dd)
{
  // An error interrupted drawing, mode(0) may not follow.
  m_in_mode = false;
  // The failed graphics call is not recorded on the display list, so its
  // partial primitives are dropped to keep the page consistent with replays.
  m_dc_buffer.clear();
  ++m_exits;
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
  const std::string s = sanitize_utf8(str);
  return cached_width(s, font, size, fallback_runs(font, s));
}

void unigd_device::dev_clip(double x0, double x1, double y0, double y1, pDevDesc dd)
{
  // Clipping inside a path is not honoured (as in grid).
  if (m_recording_path)
  {
    return;
  }
  if (m_tile != nullptr)
  {
    if (!m_dc_buffer.empty())
    {
      m_tile->put(std::move(m_dc_buffer));
    }
    m_tile->clip(normalize_rect(x0, y0, x1, y1));
    return;
  }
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

  if (!replaying)
  {
    if (m_target.get_newest_index() >= 0)  // no previous pages
    {
      if (m_newest_replayable)
      {
        m_history.put_last(m_target.get_newest_index(), dd);
      }
      else
      {
        m_history.put(m_target.get_newest_index(),
                      R_NilValue);  // see m_newest_replayable
      }
    }
    m_newest_replayable = true;
    m_target.set_index(static_cast<int>(m_data_store->append({width, height})));
    m_target.set_newest_index(m_target.get_index());
  }
  else
  {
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

// Line of the outlines of a path: only their geometry counts.
static const renderers::LineInfo outline_line = renderers::DrawState{}.line;

void unigd_device::dev_line(double x1, double y1, double x2, double y2, pGEcontext gc,
                            pDevDesc dd)
{
  if (discarding())
  {
    return;
  }
  if (m_recording_path)
  {
    if (m_path_lines)
    {
      m_dc_buffer.line(outline_line, {x1, y1}, {x2, y2}, nullptr);
    }
    return;
  }
  m_dc_buffer.line(gc_lineinfo(gc), {x1, y1}, {x2, y2}, m_mask);
}

void unigd_device::dev_text(double x, double y, const char* str, double rot, double hadj,
                            pGEcontext gc, pDevDesc dd)
{
  if (discarding() || m_recording_path)
  {
    return;
  }
  const auto& font = resolve_font(gc->fontfamily, gc->fontface);
  std::string s = sanitize_utf8(str);
  auto runs = fallback_runs(font, s);
  const double width = cached_width(s, font, gc->ps * gc->cex, runs);
  std::vector<renderers::FontRun> font_runs;
  font_runs.reserve(runs.size());
  for (const auto& run : runs)
  {
    font_runs.push_back({run.begin, run.end, run.font.family});
  }

  m_dc_buffer.text(
      gc->col,
      {font.weight, is_italic(gc->fontface), font.name, font.features_css, font.generic},
      gc->cex * gc->ps, {x, y}, s, rot, hadj, width, {font_runs.data(), font_runs.size()},
      m_mask);
}

void unigd_device::dev_rect(double x0, double y0, double x1, double y1, pGEcontext gc,
                            pDevDesc dd)
{
  if (discarding())
  {
    return;
  }
  if (m_recording_path)
  {
    // The corners in the order R's Cairo device adds them to a path.
    const double x[4] = {x0, x1, x1, x0};
    const double y[4] = {y0, y0, y1, y1};
    m_dc_buffer.polygon(outline_line, 0, nullptr, 4, x, y, nullptr);
    return;
  }
  m_dc_buffer.rect(gc_lineinfo(gc), gc_fill(gc), pattern_fill(gc),
                   normalize_rect(x0, y0, x1, y1), m_mask);
}

void unigd_device::dev_circle(double x, double y, double r, pGEcontext gc, pDevDesc dd)
{
  if (discarding())
  {
    return;
  }
  if (m_recording_path)
  {
    m_dc_buffer.circle(outline_line, 0, nullptr, {x, y}, r, nullptr);
    return;
  }
  m_dc_buffer.circle(gc_lineinfo(gc), gc_fill(gc), pattern_fill(gc), {x, y}, r, m_mask);
}

void unigd_device::dev_polygon(int n, double* x, double* y, pGEcontext gc, pDevDesc dd)
{
  if (discarding())
  {
    return;
  }
  if (m_recording_path)
  {
    m_dc_buffer.polygon(outline_line, 0, nullptr, n, x, y, nullptr);
    return;
  }
  m_dc_buffer.polygon(gc_lineinfo(gc), gc_fill(gc), pattern_fill(gc), n, x, y, m_mask);
}

void unigd_device::dev_polyline(int n, double* x, double* y, pGEcontext gc, pDevDesc dd)
{
  if (discarding())
  {
    return;
  }
  if (m_recording_path)
  {
    m_dc_buffer.polyline(outline_line, n, x, y, nullptr);
    return;
  }
  m_dc_buffer.polyline(gc_lineinfo(gc), n, x, y, m_mask);
}

void unigd_device::dev_path(double* x, double* y, int npoly, int* nper, Rboolean winding,
                            pGEcontext gc, pDevDesc dd)
{
  if (discarding())
  {
    return;
  }
  if (m_recording_path)
  {
    m_dc_buffer.path(outline_line, 0, nullptr, npoly, nper, x, y, winding, nullptr);
    return;
  }
  m_dc_buffer.path(gc_lineinfo(gc), gc_fill(gc), pattern_fill(gc), npoly, nper, x, y,
                   winding, m_mask);
}

void unigd_device::dev_raster(unsigned int* raster, int w, int h, double x, double y,
                              double width, double height, double rot,
                              Rboolean interpolate, pGEcontext gc, pDevDesc dd)
{
  if (discarding() || m_recording_path)
  {
    return;
  }
  const double abs_height = std::fabs(height);
  const double abs_width = std::fabs(width);

  m_dc_buffer.raster(raster, {w, h}, {x, y - abs_height, abs_width, abs_height}, rot,
                     interpolate, m_mask);
}

// PATTERNS

// As R's Cairo device (cairoFns.c): patterns live until R releases them, R
// refers to them by an index, and a tiling pattern is what its function draws.

const renderers::pattern_ptr& unigd_device::pattern_fill(pGEcontext gc) const
{
  static const renderers::pattern_ptr none;
  const SEXP ref = gc->patternFill;
  if (ref == R_NilValue || TYPEOF(ref) != INTSXP || Rf_xlength(ref) < 1)
  {
    return none;
  }
  const int index = INTEGER(ref)[0];
  return (index >= 0 && static_cast<std::size_t>(index) < m_patterns.size())
             ? m_patterns[index]
             : none;
}

static renderers::Pattern::Extend pattern_extend(int t_extend)
{
  switch (t_extend)
  {
    case R_GE_patternExtendRepeat:
      return renderers::Pattern::REPEAT;
    case R_GE_patternExtendReflect:
      return renderers::Pattern::REFLECT;
    case R_GE_patternExtendNone:
      return renderers::Pattern::NONE;
    default:
      return renderers::Pattern::PAD;
  }
}

class unigd_device::definition_scope
{
 public:
  explicit definition_scope(unigd_device* t_dev)
      : m_dev(t_dev)
      , m_outer(std::move(t_dev->m_dc_buffer))
      , m_outer_tile(t_dev->m_tile)
      , m_outer_path(t_dev->m_recording_path)
      , m_outer_lines(t_dev->m_path_lines)
      , m_in_mode(t_dev->m_in_mode)
      , m_exits(t_dev->m_exits)
  {
  }

  // Restores the outer drawing, also if the R code failed, unless
  // dev_onExit() dropped it since.
  ~definition_scope()
  {
    m_dev->m_tile = m_outer_tile;
    m_dev->m_recording_path = m_outer_path;
    m_dev->m_path_lines = m_outer_lines;
    if (m_dev->m_exits == m_exits)
    {
      m_dev->m_dc_buffer = std::move(m_outer);
      m_dev->m_in_mode = m_in_mode;
    }
  }

  definition_scope(const definition_scope&) = delete;
  definition_scope& operator=(const definition_scope&) = delete;

 private:
  unigd_device* m_dev;
  renderers::DrawStream m_outer;
  renderers::Page* m_outer_tile;
  bool m_outer_path;
  bool m_outer_lines;
  bool m_in_mode;
  unsigned m_exits;
};

std::unique_ptr<renderers::Page> unigd_device::record_tile(SEXP t_fun, pDevDesc dd)
{
  std::unique_ptr<renderers::Page> tile(new renderers::Page(
      0, {std::fabs(dd->right - dd->left), std::fabs(dd->bottom - dd->top)}));
  tile->fill = renderers::color::rgba(255, 255, 255, 0);

  const definition_scope scope(this);
  m_tile = tile.get();
  m_recording_path = false;

  cpp11::sexp call(cpp11::safe[Rf_lang1](t_fun));
  cpp11::safe[Rf_eval](call, R_GlobalEnv);
  if (!m_dc_buffer.empty())
  {
    tile->put(std::move(m_dc_buffer));
  }
  return tile;
}

// R's references are allocated in the dev_*() callbacks, once the locals of
// the new_*() helpers are gone (rchk).

SEXP unigd_device::dev_setPattern(SEXP pattern, pDevDesc dd)
{
  return cpp11::safe[Rf_ScalarInteger](new_pattern(pattern, dd));
}

int unigd_device::new_pattern(SEXP pattern, pDevDesc dd)
{
  auto p = std::make_shared<renderers::Pattern>();
  switch (R_GE_patternType(pattern))
  {
    case R_GE_linearGradientPattern:
      p->type = renderers::Pattern::LINEAR_GRADIENT;
      p->extend = pattern_extend(R_GE_linearGradientExtend(pattern));
      p->p1 = {R_GE_linearGradientX1(pattern), R_GE_linearGradientY1(pattern)};
      p->p2 = {R_GE_linearGradientX2(pattern), R_GE_linearGradientY2(pattern)};
      for (int i = 0; i < R_GE_linearGradientNumStops(pattern); ++i)
      {
        p->stops.push_back({R_GE_linearGradientStop(pattern, i),
                            static_cast<color_t>(R_GE_linearGradientColour(pattern, i))});
      }
      break;
    case R_GE_radialGradientPattern:
      p->type = renderers::Pattern::RADIAL_GRADIENT;
      p->extend = pattern_extend(R_GE_radialGradientExtend(pattern));
      p->p1 = {R_GE_radialGradientCX1(pattern), R_GE_radialGradientCY1(pattern)};
      p->r1 = R_GE_radialGradientR1(pattern);
      p->p2 = {R_GE_radialGradientCX2(pattern), R_GE_radialGradientCY2(pattern)};
      p->r2 = R_GE_radialGradientR2(pattern);
      for (int i = 0; i < R_GE_radialGradientNumStops(pattern); ++i)
      {
        p->stops.push_back({R_GE_radialGradientStop(pattern, i),
                            static_cast<color_t>(R_GE_radialGradientColour(pattern, i))});
      }
      break;
    case R_GE_tilingPattern:
    {
      p->type = renderers::Pattern::TILING;
      p->extend = pattern_extend(R_GE_tilingPatternExtend(pattern));
      // R gives the bottom left corner: on this device the height is negative.
      const double x = R_GE_tilingPatternX(pattern);
      const double y = R_GE_tilingPatternY(pattern);
      p->tile = normalize_rect(x, y, x + R_GE_tilingPatternWidth(pattern),
                               y + R_GE_tilingPatternHeight(pattern));
      p->content = record_tile(R_GE_tilingPatternFunction(pattern), dd);
      break;
    }
    default:
      return -1;
  }
  // The lowest free index, as R's Cairo device.
  std::size_t index = 0;
  while (index < m_patterns.size() && m_patterns[index])
  {
    ++index;
  }
  if (index == m_patterns.size())
  {
    m_patterns.emplace_back();
  }
  m_patterns[index] = std::move(p);
  return static_cast<int>(index);
}

void unigd_device::dev_releasePattern(SEXP ref, pDevDesc dd)
{
  // NULL releases all patterns.
  if (ref == R_NilValue)
  {
    m_patterns.clear();
    return;
  }
  const int index = INTEGER(ref)[0];
  if (index < 0)
  {
    return;  // never set
  }
  if (static_cast<std::size_t>(index) < m_patterns.size() && m_patterns[index])
  {
    m_patterns[index].reset();
  }
  else
  {
    cpp11::warning("Attempt to release non-existent pattern");
  }
}

// CLIPPING PATHS

// As R's Cairo device (cairoFns.c): a clipping path replaces the clip
// rectangle (and a clip rectangle the path), R refers to it by an index, and
// it lives until R releases it.

renderers::clip_path_ptr unigd_device::record_path(SEXP t_fun, bool t_winding,
                                                   bool t_lines)
{
  auto path = std::make_shared<renderers::ClipPath>();
  path->winding = t_winding;

  const definition_scope scope(this);
  m_recording_path = true;
  m_path_lines = t_lines;

  cpp11::sexp call(cpp11::safe[Rf_lang1](t_fun));
  cpp11::safe[Rf_eval](call, R_GlobalEnv);
  path->outlines = std::move(m_dc_buffer);
  return path;
}

void unigd_device::clip_to(const renderers::clip_path_ptr& t_path)
{
  if (m_tile != nullptr)
  {
    if (!m_dc_buffer.empty())
    {
      m_tile->put(std::move(m_dc_buffer));
    }
    m_tile->clip(t_path);
    return;
  }
  if (m_target.is_void())
  {
    return;
  }
  // Buffered calls belong to the previous clip region.
  if (!m_dc_buffer.empty())
  {
    flush_dc_buffer(true);
  }
  m_data_store->clip(m_target.get_index(), t_path);
}

int unigd_device::new_clip_path(SEXP path, bool winding)
{
  auto p = record_path(path, winding, false);
  std::size_t index = 0;
  while (index < m_clip_paths.size() && m_clip_paths[index])
  {
    ++index;
  }
  if (index == m_clip_paths.size())
  {
    m_clip_paths.emplace_back();
  }
  m_clip_paths[index] = p;
  clip_to(p);
  return static_cast<int>(index);
}

SEXP unigd_device::dev_setClipPath(SEXP path, SEXP ref, pDevDesc dd)
{
  // A path set while one is recorded is ignored, as R's graphics engine
  // ignores it ("device is appending path"): it would clip the page.
  if (m_recording_path)
  {
    return R_NilValue;
  }
  // A new path takes the lowest free index.
  const bool winding = R_GE_clipPathFillRule(path) != R_GE_evenOddRule;
  if (ref == R_NilValue)
  {
    return cpp11::safe[Rf_ScalarInteger](new_clip_path(path, winding));
  }
  if (TYPEOF(ref) != INTSXP || Rf_xlength(ref) < 1 || INTEGER(ref)[0] < 0)
  {
    return R_NilValue;
  }
  // Reusing a path gives no new reference.
  const auto index = static_cast<std::size_t>(INTEGER(ref)[0]);
  if (index < m_clip_paths.size() && m_clip_paths[index])
  {
    clip_to(m_clip_paths[index]);
    return R_NilValue;
  }
  // A path that does not exist (any more) is recorded again at its index.
  auto p = record_path(path, winding, false);
  if (index >= m_clip_paths.size())
  {
    m_clip_paths.resize(index + 1);
  }
  m_clip_paths[index] = p;
  clip_to(p);
  cpp11::warning("Attempt to reuse non-existent clipping path");
  return R_NilValue;
}

void unigd_device::dev_releaseClipPath(SEXP ref, pDevDesc dd)
{
  // NULL releases all clipping paths. Pages keep the paths they clip to.
  if (ref == R_NilValue)
  {
    m_clip_paths.clear();
    return;
  }
  if (TYPEOF(ref) != INTSXP)
  {
    return;
  }
  for (R_xlen_t i = 0; i < Rf_xlength(ref); ++i)
  {
    const int index = INTEGER(ref)[i];
    if (index < 0)
    {
      continue;  // never set
    }
    if (static_cast<std::size_t>(index) < m_clip_paths.size() && m_clip_paths[index])
    {
      m_clip_paths[index].reset();
    }
    else
    {
      cpp11::warning("Attempt to release non-existent clipping path");
    }
  }
}

// MASKS

// As R's Cairo device (cairoFns.c): a mask is what its function draws, drawn
// with the mask in effect, R refers to it by an index, and it lives until R
// releases it. Unlike R's Cairo device, luminance masks are supported too.

SEXP unigd_device::dev_setMask(SEXP mask, SEXP ref, pDevDesc dd)
{
  if (mask == R_NilValue)
  {
    m_mask.reset();
    return R_NilValue;
  }
  // A mask set while a clipping path is recorded is ignored, as R's graphics
  // engine ignores it ("device is appending path").
  if (m_recording_path)
  {
    return R_NilValue;
  }
  if (ref != R_NilValue && TYPEOF(ref) == INTSXP && Rf_xlength(ref) > 0)
  {
    const int index = INTEGER(ref)[0];
    if (index < 0)
    {
      m_mask.reset();
      return cpp11::safe[Rf_ScalarInteger](index);
    }
    // Reusing a mask gives its reference again.
    if (static_cast<std::size_t>(index) < m_masks.size() && m_masks[index])
    {
      m_mask = m_masks[index];
      return cpp11::safe[Rf_ScalarInteger](index);
    }
    // A mask that does not exist (any more) is recorded again as a new one.
  }
  return cpp11::safe[Rf_ScalarInteger](new_mask(mask, dd));
}

int unigd_device::new_mask(SEXP mask, pDevDesc dd)
{
  auto m = std::make_shared<renderers::Mask>();
  m->luminance = R_GE_maskType(mask) == R_GE_luminanceMask;
  m->content = record_tile(mask, dd);
  // The lowest free index, as R's Cairo device.
  std::size_t index = 0;
  while (index < m_masks.size() && m_masks[index])
  {
    ++index;
  }
  if (index == m_masks.size())
  {
    m_masks.emplace_back();
  }
  m_masks[index] = m;
  m_mask = std::move(m);
  return static_cast<int>(index);
}

void unigd_device::dev_releaseMask(SEXP ref, pDevDesc dd)
{
  // NULL releases all masks and ends masking. Pages keep the masks they use.
  if (ref == R_NilValue)
  {
    m_masks.clear();
    m_mask.reset();
    return;
  }
  if (TYPEOF(ref) != INTSXP)
  {
    return;
  }
  for (R_xlen_t i = 0; i < Rf_xlength(ref); ++i)
  {
    const int index = INTEGER(ref)[i];
    if (index < 0)
    {
      continue;  // never set
    }
    if (static_cast<std::size_t>(index) < m_masks.size() && m_masks[index])
    {
      m_masks[index].reset();
    }
    else
    {
      cpp11::warning("Attempt to release non-existent mask");
    }
  }
}

// GROUPS

// As R's Cairo device (cairoFns.c): a group is what its destination and
// source draw, R refers to it by an index, and it lives until R releases it.

SEXP unigd_device::dev_defineGroup(SEXP source, int op, SEXP destination, pDevDesc dd)
{
  // A group defined while a path is recorded is ignored, as R's graphics
  // engine ignores it ("device is appending path").
  if (m_recording_path)
  {
    return R_NilValue;
  }
  return cpp11::safe[Rf_ScalarInteger](new_group(source, op, destination, dd));
}

int unigd_device::new_group(SEXP source, int op, SEXP destination, pDevDesc dd)
{
  // The lowest free index, held while the group is recorded, so groups
  // defined inside it get others (as R's Cairo device).
  std::size_t index = 0;
  while (index < m_groups.size() && m_groups[index])
  {
    ++index;
  }
  if (index == m_groups.size())
  {
    m_groups.emplace_back();
  }
  static const renderers::group_ptr pending = std::make_shared<renderers::Group>();
  m_groups[index] = pending;

  // Frees the index if recording fails.
  struct hold
  {
    std::vector<renderers::group_ptr>* groups;
    std::size_t index;

    ~hold()
    {
      if (index < groups->size() && (*groups)[index] == pending)
      {
        (*groups)[index].reset();
      }
    }
  } held{&m_groups, index};

  auto g = std::make_shared<renderers::Group>();
  g->op = (op >= R_GE_compositeClear && op <= R_GE_compositeExclusion)
              ? static_cast<renderers::Group::Op>(op)
              : renderers::Group::OVER;
  // The destination first (drawn with "over"), then the source.
  if (destination != R_NilValue)
  {
    g->destination = record_tile(destination, dd);
  }
  g->source = record_tile(source, dd);
  if (index >= m_groups.size())
  {
    m_groups.resize(index + 1);  // released meanwhile
  }
  m_groups[index] = std::move(g);
  return static_cast<int>(index);
}

void unigd_device::dev_useGroup(SEXP ref, SEXP trans, pDevDesc dd)
{
  if (m_recording_path || ref == R_NilValue || TYPEOF(ref) != INTSXP ||
      Rf_xlength(ref) < 1)
  {
    return;
  }
  const int index = INTEGER(ref)[0];
  if (index < 0)
  {
    cpp11::warning("Groups exhausted");
    return;
  }
  if (static_cast<std::size_t>(index) >= m_groups.size() || !m_groups[index])
  {
    cpp11::warning("Unknown group");
    return;
  }
  if (discarding())
  {
    return;
  }
  // R's 3x3 matrix transforms row vectors: (x, y, 1) %*% trans.
  renderers::Transform t{1, 0, 0, 1, 0, 0};
  if (trans != R_NilValue && TYPEOF(trans) == REALSXP && Rf_xlength(trans) >= 9)
  {
    const double* m = REAL(trans);
    t = {m[0], m[3], m[1], m[4], m[2], m[5]};
  }
  m_dc_buffer.group(m_groups[index], t, m_mask);
}

void unigd_device::dev_releaseGroup(SEXP ref, pDevDesc dd)
{
  // NULL releases all groups. Pages keep the groups they use.
  if (ref == R_NilValue)
  {
    m_groups.clear();
    return;
  }
  if (TYPEOF(ref) != INTSXP)
  {
    return;
  }
  for (R_xlen_t i = 0; i < Rf_xlength(ref); ++i)
  {
    const int index = INTEGER(ref)[i];
    if (index < 0)
    {
      continue;  // never defined
    }
    if (static_cast<std::size_t>(index) < m_groups.size() && m_groups[index])
    {
      m_groups[index].reset();
    }
    else
    {
      cpp11::warning("Attempt to release non-existent group");
    }
  }
}

// STROKING AND FILLING PATHS

// As R's Cairo device (cairoFns.c): what the path's function draws adds its
// outlines to one path (as for clipping paths), which is stroked and/or
// filled with gc.

void unigd_device::stroke_fill(SEXP t_fun, int t_rule, pGEcontext gc, bool t_stroke,
                               bool t_fill)
{
  // A path drawn while one is recorded is ignored, as R's graphics engine
  // ignores it ("device is appending path").
  if (m_recording_path)
  {
    return;
  }
  auto path = record_path(t_fun, t_rule != R_GE_evenOddRule, true);
  if (discarding())
  {
    return;
  }
  renderers::LineInfo line = gc_lineinfo(gc);
  if (!t_stroke)
  {
    line.col = renderers::color::rgba(0, 0, 0, 0);
  }
  static const renderers::pattern_ptr none;
  m_dc_buffer.stroke_fill(line, t_fill ? gc_fill(gc) : renderers::color::rgba(0, 0, 0, 0),
                          t_fill ? pattern_fill(gc) : none, path, m_mask);
}

void unigd_device::dev_stroke(SEXP path, const pGEcontext gc, pDevDesc dd)
{
  stroke_fill(path, R_GE_nonZeroWindingRule, gc, true, false);
}

void unigd_device::dev_fill(SEXP path, int rule, const pGEcontext gc, pDevDesc dd)
{
  stroke_fill(path, rule, gc, false, true);
}

void unigd_device::dev_fillStroke(SEXP path, int rule, const pGEcontext gc, pDevDesc dd)
{
  stroke_fill(path, rule, gc, true, true);
}

// GLYPHS

// As R's Cairo device (cairoFns.c): glyph IDs of a font file, each drawn at
// its position, rotated about it. Their outlines are taken from the font with
// systemfonts when R draws them (renderers do not run on the R thread), at
// glyph_ref_size so that one outline serves every size.

// A font for systemfonts, with the variable font axes it points to.
struct GlyphFontSettings
{
  FontSettings2 font;
  std::vector<int> axes;    // OpenType tags
  std::vector<int> coords;  // 16.16 fixed point
};

namespace
{
constexpr double glyph_ref_size = 1000;
// Resolution of the images of bitmap glyphs (as svglite).
constexpr double glyph_image_res = 300;
// Largest distance (bigpts) of the polygons glyph outlines are added to a
// path as from their curves.
constexpr double glyph_flatness = 0.05;

// The outline in a path string of systemfonts (M, L, Q and C commands with
// absolute coordinates, contours separated by Z), divided by t_size.
std::shared_ptr<renderers::GlyphOutline> parse_glyph_path(const std::string& t_path,
                                                          double t_size)
{
  using renderers::GlyphOutline;
  auto o = std::make_shared<GlyphOutline>();
  const char* p = t_path.c_str();
  const auto number = [&](double* t_v)
  {
    char* end = nullptr;
    *t_v = std::strtod(p, &end);
    if (end == p || !std::isfinite(*t_v))
    {
      return false;
    }
    p = end;
    return true;
  };
  bool open = false;
  for (;;)
  {
    while (*p == ' ')
    {
      ++p;
    }
    const char cmd = *p;
    if (cmd == '\0')
    {
      break;
    }
    ++p;
    int npoints = 0;
    GlyphOutline::Op op = GlyphOutline::LINE;
    switch (cmd)
    {
      case 'M':
        op = GlyphOutline::MOVE;
        npoints = 1;
        break;
      case 'L':
        npoints = 1;
        break;
      case 'Q':
        op = GlyphOutline::QUAD;
        npoints = 2;
        break;
      case 'C':
        op = GlyphOutline::CUBIC;
        npoints = 3;
        break;
      case 'Z':
        continue;
      default:
        return nullptr;
    }
    if (op != GlyphOutline::MOVE && !open)
    {
      return nullptr;
    }
    open = true;
    o->ops.push_back(op);
    for (int i = 0; i < npoints; ++i)
    {
      gvertex<double> v{0, 0};
      if (!number(&v.x) || !number(&v.y))
      {
        return nullptr;
      }
      v = {v.x / t_size, v.y / t_size};
      o->radius = std::max(o->radius, std::hypot(v.x, v.y));
      o->points.push_back(v);
    }
  }
  return o;
}

// Number of line segments a curve with the second differences t_d of its
// control points is drawn with (cubic curves: 3 times the larger one), so
// that it deviates less than glyph_flatness.
int curve_segments(double t_d)
{
  const double n = std::ceil(std::sqrt(t_d / (4 * glyph_flatness)));
  return std::isfinite(n) ? static_cast<int>(std::min(std::max(n, 1.0), 64.0)) : 1;
}
}  // namespace

GlyphFaceCache& unigd_device::glyph_face(SEXP t_font)
{
  const char* file = R_GE_glyphFontFile(t_font);
  const int index = R_GE_glyphFontIndex(t_font);
  const char* family = R_GE_glyphFontFamily(t_font);
  const double weight = R_GE_glyphFontWeight(t_font);
  const int style = R_GE_glyphFontStyle(t_font);
  std::string key = fmt::format("{}\n{}\n{}\n{}\n{}", file, index, family, weight, style);
  std::vector<renderers::FontVariation> variations;
#if R_GE_version >= 17
  // Axis names are 4 ASCII letters (checked by R). Values are finite and in
  // the 16.16 range, and the last of an axis given twice wins, so that Cairo,
  // the outlines and JSON output see the same axes.
  constexpr double max_coord = 2147483647.0 / 65536;
  const int nvar = R_GE_glyphFontNumVar(t_font);
  for (int i = 0; i < nvar; ++i)
  {
    const double value = R_GE_glyphFontVarValue(t_font, i);
    if (!std::isfinite(value))
    {
      continue;
    }
    const renderers::FontVariation v{R_GE_glyphFontVarAxis(t_font, i),
                                     std::min(std::max(value, -32768.0), max_coord)};
    const auto same = std::find_if(variations.begin(), variations.end(),
                                   [&](const renderers::FontVariation& t_v)
                                   { return t_v.axis == v.axis; });
    if (same != variations.end())
    {
      same->value = v.value;
    }
    else
    {
      variations.push_back(v);
    }
  }
  for (const auto& v : variations)
  {
    fmt::format_to(std::back_inserter(key), "\n{}={}", v.axis, v.value);
  }
#endif
  auto it = m_glyph_faces.find(key);
  if (it != m_glyph_faces.end())
  {
    return it->second;
  }
  auto face = std::make_shared<renderers::GlyphFace>();
  face->file = file;
  face->index = index;
  face->family = family;
  face->weight = weight;
  face->style = style;
  auto settings = std::make_shared<GlyphFontSettings>();
  FontSettings2& font = settings->font;
  font.index = static_cast<unsigned int>(std::max(index, 0));
  for (const auto& v : variations)
  {
    const std::string tag = (v.axis + "    ").substr(0, 4);
    settings->axes.push_back(static_cast<int>(
        (static_cast<uint32_t>(static_cast<unsigned char>(tag[0])) << 24) |
        (static_cast<uint32_t>(static_cast<unsigned char>(tag[1])) << 16) |
        (static_cast<uint32_t>(static_cast<unsigned char>(tag[2])) << 8) |
        static_cast<uint32_t>(static_cast<unsigned char>(tag[3]))));
    settings->coords.push_back(static_cast<int>(std::lround(v.value * 65536.0)));
  }
  font.axes = settings->axes.data();
  font.coords = settings->coords.data();
  font.n_axes = static_cast<int>(settings->axes.size());
  face->variations = std::move(variations);
  GlyphFaceCache cache;
  cache.face = face;
  cache.settings = settings;
  if (std::strlen(file) > PATH_MAX)
  {
    cpp11::warning("Font file path too long: %s", file);
    return m_glyph_faces.emplace(key, std::move(cache)).first->second;
  }
  std::strcpy(font.file, file);
  // Whether systemfonts can load the font (not a glyph: a bitmap font can
  // lack one for glyph 0), without its warning per glyph. R's Cairo device
  // warns too, then draws with the family, which does not have these glyph
  // IDs: nothing is drawn instead.
  // systemfonts calls can jump out (an R error, or a warning with warn = 2).
  int loaded = 0;
  cpp11::unwind_protect(
      [&]
      {
        char name[256];
        loaded = systemfonts::ver2::get_font_family(font, name, sizeof(name));
      });
  cache.found = loaded != 0;
  if (!cache.found)
  {
    cpp11::warning("Font file not found or not readable: %s", file);
  }
  return m_glyph_faces.emplace(key, std::move(cache)).first->second;
}

std::shared_ptr<const renderers::GlyphOutline> unigd_device::glyph_outline(
    GlyphFaceCache& t_face, uint32_t t_id, double t_size, int t_col)
{
  if (!t_face.found)
  {
    return nullptr;
  }
  // Runs keep the outlines they use.
  if (m_glyph_outlines >= 65536 || m_glyph_image_bytes >= 64 * 1024 * 1024)
  {
    for (auto& f : m_glyph_faces)
    {
      f.second.outlines.clear();
      f.second.bitmaps.clear();
    }
    m_glyph_outlines = 0;
    m_glyph_image_bytes = 0;
  }
  const auto it = t_face.outlines.find(t_id);
  const bool known = it != t_face.outlines.end();
  if (known && it->second)
  {
    return it->second;
  }
  const FontSettings2& font = t_face.settings->font;
  if (!known)
  {
    // y down: the outline is mirrored.
    double t[6] = {1, 0, 0, -1, 0, 0};
    bool no_outline = false;
    std::string path;
    cpp11::unwind_protect(
        [&]
        {
          path = systemfonts::ver2::get_glyph_path(static_cast<int>(t_id), t, font,
                                                   glyph_ref_size, &no_outline);
        });
    ++m_glyph_outlines;
    // Bitmap glyphs (no outline) are null here, empty glyphs have no contours.
    std::shared_ptr<const renderers::GlyphOutline> o;
    if (!no_outline)
    {
      o = parse_glyph_path(path, glyph_ref_size);
      if (!o)
      {
        o = std::make_shared<renderers::GlyphOutline>();
      }
    }
    t_face.outlines.emplace(t_id, o);
    if (o)
    {
      return o;
    }
  }
  // A bitmap glyph: an image for this size, and colour unless it has its own
  // (cached with colour 0, which is transparent and not drawn).
  auto b = t_face.bitmaps.find(std::make_tuple(t_id, t_size, 0));
  if (b == t_face.bitmaps.end())
  {
    b = t_face.bitmaps.find(std::make_tuple(t_id, t_size, t_col));
  }
  if (b != t_face.bitmaps.end())
  {
    return b->second;
  }
  auto key = std::make_tuple(t_id, t_size, t_col);
  ++m_glyph_outlines;
  std::shared_ptr<renderers::GlyphOutline> o;
  cpp11::sexp raster(cpp11::unwind_protect(
      [&]
      {
        return systemfonts::ver2::get_glyph_raster(static_cast<int>(t_id), font, t_size,
                                                   glyph_image_res, t_col);
      }));
  if (raster != R_NilValue && TYPEOF(raster) == INTSXP)
  {
    // size: height and width, offset: from the origin to the top and left
    // edges (bigpts, y up). Each attribute is read before the next call into
    // R (rchk).
    const SEXP size_sym = Rf_install("size");
    const SEXP offset_sym = Rf_install("offset");
    double size_hw[2] = {0, 0};
    double offset_tl[2] = {0, 0};
    bool has_box = false;
    {
      const SEXP size = Rf_getAttrib(raster, size_sym);
      if (TYPEOF(size) == REALSXP && Rf_xlength(size) >= 2)
      {
        size_hw[0] = REAL(size)[0];
        size_hw[1] = REAL(size)[1];
        has_box = true;
      }
    }
    {
      const SEXP offset = Rf_getAttrib(raster, offset_sym);
      if (TYPEOF(offset) == REALSXP && Rf_xlength(offset) >= 2)
      {
        offset_tl[0] = REAL(offset)[0];
        offset_tl[1] = REAL(offset)[1];
      }
      else
      {
        has_box = false;
      }
    }
    const int w = Rf_ncols(raster);
    const int h = Rf_nrows(raster);
    if (has_box && w > 0 && h > 0 && Rf_xlength(raster) == static_cast<R_xlen_t>(w) * h)
    {
      o = std::make_shared<renderers::GlyphOutline>();
      // By column, rows from the top: by row for R rasters.
      const int* px = INTEGER(raster);
      o->raster.resize(static_cast<std::size_t>(w) * h);
      for (std::size_t j = 0; j < static_cast<std::size_t>(h); ++j)
      {
        for (std::size_t k = 0; k < static_cast<std::size_t>(w); ++k)
        {
          o->raster[j * w + k] = static_cast<unsigned int>(px[j + k * h]);
        }
      }
      o->wh = {w, h};
      m_glyph_image_bytes += o->raster.size() * sizeof(unsigned int);
      // Grey bitmaps are drawn in t_col: any other colour is the glyph's own.
      for (const unsigned int c : o->raster)
      {
        if (R_ALPHA(c) != 0 &&
            (c & 0xFFFFFFu) != (static_cast<unsigned int>(t_col) & 0xFFFFFFu))
        {
          std::get<2>(key) = 0;
          break;
        }
      }
      o->box = {offset_tl[1], -offset_tl[0], size_hw[1], size_hw[0]};
    }
  }
  t_face.bitmaps.emplace(key, o);
  return o;
}

void unigd_device::dev_glyph(int n, int* glyphs, double* x, double* y, SEXP font,
                             double size, int colour, double rot, pDevDesc dd)
{
  if (discarding() || n <= 0 || !std::isfinite(size) || !std::isfinite(rot))
  {
    return;
  }
  auto& face = glyph_face(font);
  auto run = std::make_shared<renderers::GlyphRun>();
  run->face = face.face;
  run->size = size;
  run->rot = rot;
  run->glyphs.reserve(static_cast<std::size_t>(n));
  std::unordered_set<const renderers::GlyphOutline*> kept;
  for (int i = 0; i < n; ++i)
  {
    if (glyphs[i] < 0 || !std::isfinite(x[i]) || !std::isfinite(y[i]))
    {
      continue;
    }
    const auto id = static_cast<uint32_t>(glyphs[i]);
    auto o = glyph_outline(face, id, size, colour);
    run->glyphs.push_back({id, {x[i], y[i]}, o.get()});
    if (o && kept.insert(o.get()).second)
    {
      run->outlines.push_back(std::move(o));
    }
  }
  if (m_recording_path)
  {
    // The outlines, as polygons (R's Cairo device: cairo_glyph_path()).
    std::vector<double> px, py;
    std::vector<int> nper;
    std::size_t start = 0;
    const auto point = [&](gvertex<double> t_p)
    {
      px.push_back(t_p.x);
      py.push_back(t_p.y);
    };
    const auto lerp = [](gvertex<double> a, gvertex<double> b, double t)
    {
      return gvertex<double>{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
    };
    renderers::for_each_glyph_contour(
        *run,
        [&](gvertex<double> t_p)
        {
          start = px.size();
          point(t_p);
        },
        point,
        [&](gvertex<double> t_p0, gvertex<double> t_c, gvertex<double> t_p)
        {
          const int k = curve_segments(
              std::hypot(t_p0.x - 2 * t_c.x + t_p.x, t_p0.y - 2 * t_c.y + t_p.y));
          for (int j = 1; j <= k; ++j)
          {
            const double t = static_cast<double>(j) / k;
            point(lerp(lerp(t_p0, t_c, t), lerp(t_c, t_p, t), t));
          }
        },
        [&](gvertex<double> t_c1, gvertex<double> t_c2, gvertex<double> t_p)
        {
          const gvertex<double> p0{px.back(), py.back()};
          const int k = curve_segments(
              3 *
              std::max(
                  std::hypot(p0.x - 2 * t_c1.x + t_c2.x, p0.y - 2 * t_c1.y + t_c2.y),
                  std::hypot(t_c1.x - 2 * t_c2.x + t_p.x, t_c1.y - 2 * t_c2.y + t_p.y)));
          for (int j = 1; j <= k; ++j)
          {
            const double t = static_cast<double>(j) / k;
            const auto a = lerp(p0, t_c1, t);
            const auto b = lerp(t_c1, t_c2, t);
            const auto c = lerp(t_c2, t_p, t);
            point(lerp(lerp(a, b, t), lerp(b, c, t), t));
          }
        },
        [&]() { nper.push_back(static_cast<int>(px.size() - start)); });
    if (!nper.empty())
    {
      m_dc_buffer.path(outline_line, 0, nullptr, static_cast<int>(nper.size()),
                       nper.data(), px.data(), py.data(), true, nullptr);
    }
    return;
  }
  m_dc_buffer.glyphs(colour, run, m_mask);
}

SEXP unigd_device::dev_capabilities(SEXP cap)
{
  cpp11::writable::list c(generic_dev::dev_capabilities(cap));
  c[R_GE_capability_patterns] = cpp11::writable::integers(
      {R_GE_linearGradientPattern, R_GE_radialGradientPattern, R_GE_tilingPattern});
  // Either fill rule (R_GE_clipPathFillRule).
  c[R_GE_capability_clippingPaths] = cpp11::writable::integers({1});
  c[R_GE_capability_masks] =
      cpp11::writable::integers({R_GE_alphaMask, R_GE_luminanceMask});
  // All operators, as R's Cairo device (renderers without one fall back, see
  // the guide).
  cpp11::writable::integers ops;
  for (int op = R_GE_compositeClear; op <= R_GE_compositeExclusion; ++op)
  {
    ops.push_back(op);
  }
  c[R_GE_capability_compositing] = ops;
  c[R_GE_capability_transformations] = cpp11::writable::integers({1});
  c[R_GE_capability_paths] = cpp11::writable::integers({1});
  c[R_GE_capability_glyphs] = cpp11::writable::integers({1});
#if R_GE_version >= 17
  c[R_GE_capability_variableFonts] = cpp11::writable::integers({1});
#endif
  return c;
}

// OTHER

void unigd_device::flush_dc_buffer(bool t_silent)
{
  if (m_dc_buffer.empty())
  {
    // A write would copy a page that a render holds.
    if (!t_silent && !m_target.is_void() &&
        m_data_store->normalize_index(m_target.get_index()))
    {
      m_data_store->touch();
    }
    return;
  }
  m_data_store->add_dc(m_target.get_index(), std::move(m_dc_buffer), t_silent);
  m_dc_buffer.clear();
}

unigd_device::rewrite_guard::rewrite_guard(unigd_device* t_dev) : m_dev(t_dev)
{
  // Plotting code that a replay runs (or par() in a clear) calling back in
  // would rewrite pages under the running rewrite.
  if (m_dev->m_rewriting)
  {
    throw std::runtime_error(
        "A unigd plot is being replayed, removed or cleared. Try again after it.");
  }
  m_dev->m_rewriting = true;
}

unigd_device::rewrite_guard::~rewrite_guard()
{
  m_dev->m_rewriting = false;
}

void unigd_device::notify_changed()
{
  m_notify_pending = false;  // covered by this notification
  if (m_client)
  {
    m_client->state_change(m_client_data);
  }
}

unigd_device::notify_on_failure::~notify_on_failure()
{
  if (!dev->m_notify_pending)
  {
    return;
  }
  try
  {
    auto self = std::static_pointer_cast<unigd_device>(dev->shared_from_this());
    async::r_thread([self]() { self->notify_if_idle(); });
  }
  catch (...)
  {
    // No IPC: on_toplevel() delivers it later.
  }
}

namespace
{
void warn_failed(const char* t_what, bool t_ok, const std::string& t_error)
{
  if (t_ok)
  {
    return;
  }
  if (t_error.empty())
  {
    cpp11::warning("%s.", t_what);
  }
  else
  {
    cpp11::warning("%s: %s", t_what, t_error.c_str());
  }
}
}  // namespace

void unigd_device::end_failed_replay(pDevDesc dd, Rboolean t_record)
{
  // Left FALSE by a recorded operation (recordGraphics()) the error ended.
  desc2GEDesc(dd)->recordGraphics = t_record;
  // Drop what the failed graphics call left.
  dev_onExit(dd);
}

// index must be a normalized (absolute) page index.
bool unigd_device::plt_prerender(int index, double width, double height)
{
  pDevDesc dd = own_pDevDesc();
  if (dd == nullptr)
  {
    return false;
  }
  rewrite_guard guard(this);
  const bool newest = index == m_target.get_newest_index();
  // Nothing to replay (no drawing, display list inhibited, no snapshot): the
  // stored page stays as it is. An older plot is replayed only if the open
  // page can be snapshotted to recreate it afterwards.
  if (newest ? (!m_newest_replayable || !PlotHistory::can_replay_current(dd))
             : !m_history.has(index) ||
                   !m_history.put_current(m_target.get_newest_index(), dd))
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
  // A replay starts unmasked (R sets the masks of the plot again). A replay of
  // the open page leaves its mask as R set it again; otherwise the open page
  // keeps the mask it draws with.
  const renderers::mask_ptr mask = std::move(m_mask);
  m_mask.reset();

  replaying = true;
  const Rboolean record = desc2GEDesc(dd)->recordGraphics;
  // An R error ends the replay (like R's own devices, the page keeps what was
  // drawn); an interrupt is let through after cleanup.
  bool ok = true;
  std::string error;
  // The unwind token of an interrupt. It is thrown again as a new
  // cpp11::unwind_exception: libc++ (clang -stdlib=libc++) loses the type of
  // an exception rethrown with std::rethrow_exception() here.
  SEXP interrupt = nullptr;
  SEXP jump_token = nullptr;
  cpp11::sexp jump_value;
  {
    // Draws into a new page at the new size; renders see the old one meanwhile.
    page_store::rewrite_scope rewrite(*m_data_store, index, {width, height});
    m_target.set_index(index);
    resize_device_to_page(dd);
    try
    {
      if (newest)
      {
        ok = PlotHistory::replay_current(dd, &error);
      }
      else
      {
        ok = m_history.play(index, dd, &error);
      }
    }
    catch (const cpp11::unwind_exception& e)
    {
      interrupt = e.token;
      // The restore below replays through the same cpp11 call. If it does
      // not jump, R_UnwindProtect() only resets the CAR of the shared token
      // (the jump's value, e.g. what a tryCatch() handler gets), which is
      // restored before the jump goes on. If it jumps, that jump wins.
      jump_token = e.token;
      jump_value = CAR(e.token);
    }
    if (!ok || interrupt)
    {
      end_failed_replay(dd, record);
    }
    // The device is at the new size and drew what was replayed: keep it. An
    // interrupted page is replayed again before it is rendered, unless drawing
    // continues on it.
    rewrite.commit(interrupt != nullptr);
  }
  bool restore_ok = true;
  std::string restore_error;
  if (!newest)
  {
    // Recreate the state of the open page; its drawing is dropped.
    m_target.set_void();
    SEXP restore_interrupt = nullptr;
    try
    {
      resize_device_to_page(dd);
      restore_ok = m_history.play(m_target.get_newest_index(), dd, &restore_error);
    }
    catch (const cpp11::unwind_exception& e)
    {
      restore_interrupt = e.token;
    }
    if (!restore_ok || restore_interrupt)
    {
      end_failed_replay(dd, record);
    }
    if (restore_interrupt)
    {
      interrupt = restore_interrupt;
      jump_token = nullptr;
    }
    m_target.set_index(m_target.get_newest_index());
  }
  if (!newest || !ok || interrupt)
  {
    m_mask = mask;
  }
  busy.commit();
  select.restore();
  if (interrupt)
  {
    if (jump_token != nullptr)
    {
      SETCAR(jump_token, jump_value);
    }
    throw cpp11::unwind_exception(interrupt);
  }
  warn_failed("Replaying the plot failed", ok, error);
  warn_failed("Restoring the open plot failed", restore_ok, restore_error);
  return true;
}

bool unigd_device::plt_clear()
{
  notify_on_failure on_failure{this};
  bool r = false;
  {
    rewrite_guard guard(this);
    busy_scope busy(this);

    // Pending calls belong to a page that is gone.
    m_dc_buffer.clear();

    // clear store
    r = m_data_store->remove_all();

    // clear history
    m_history.clear();
    m_target.set_void();
    m_target.set_newest_index(-1);
    m_newest_replayable = true;
    busy.commit();
    // If par() fails, the client is notified once R is idle (never while
    // the error unwinds).
    m_notify_pending = true;

    if (m_reset_par.size() != 0 && own_pDevDesc() != nullptr)
    {
      scoped_select select(this);
      const auto par = cpp11::package("graphics")["par"];
      par(m_reset_par);
      select.restore();
    }
  }

  // After the guard, so the client may call back in.
  notify_changed();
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
  notify_on_failure on_failure{this};

  bool ok = true;
  std::string error;
  SEXP interrupt = nullptr;  // unwind token, see plt_prerender()
  {
    rewrite_guard guard(this);
    busy_scope busy(this);
    const int newest = m_target.get_newest_index();
    const bool replay = (index == newest && index > 0);
    // Set up the rewrite of the page before last first: nothing has changed
    // yet if that fails.
    std::unique_ptr<page_store::rewrite_scope> rewrite;
    if (replay && m_history.has(newest - 1))
    {
      rewrite.reset(new page_store::rewrite_scope(*m_data_store, newest - 1,
                                                  m_data_store->size(newest - 1)));
    }

    // remove from store
    if (!m_data_store->remove(index, false))
    {
      return false;
    }
    // Delivered once R is idle if what follows fails (see plt_clear()).
    m_notify_pending = true;

    // remove from history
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
      // The display list holds the removed plot until a replayed snapshot
      // replaces it (below): until then, and without one, the remaining plot
      // keeps its stored drawing.
      m_newest_replayable = false;
    }
    else if (index < newest && !m_target.is_void() && m_target.get_index() > index)
    {
      // later pages moved down by one
      m_target.set_index(m_target.get_index() - 1);
    }
    m_target.set_newest_index(newest - 1);
    busy.commit();

    if (rewrite)
    {
      scoped_select select(this);
      replaying = true;
      const Rboolean record = desc2GEDesc(dd)->recordGraphics;
      resize_device_to_page(dd);
      m_mask.reset();
      // recreate state of the element before last
      try
      {
        ok = m_history.play(newest - 1, dd, &error);
      }
      catch (const cpp11::unwind_exception& e)
      {
        interrupt = e.token;
      }
      if (!ok || interrupt)
      {
        end_failed_replay(dd, record);
      }
      else
      {
        m_newest_replayable = true;
      }
      rewrite->commit(interrupt != nullptr);
      select.restore();
    }
  }

  if (interrupt)
  {
    throw cpp11::unwind_exception(interrupt);
  }
  // After the guard, so the client may call back in.
  notify_changed();
  warn_failed("Replaying the plot failed", ok, error);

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

  const auto status =
      m_data_store->render_if_size(*index_norm, t_renderer, t_scale, {width, height});
  if (status != page_store::render_status::size_mismatch)
  {
    return status == page_store::render_status::rendered;
  }
  plt_prerender(*index_norm, width, height);
  // With nothing to replay, the stored page at its stored size.
  return m_data_store->render(*index_norm, t_renderer, t_scale);
}

int unigd_device::plt_index(ex::plot_id_t id)
{
  const auto index = m_data_store->find_index(id);
  return index ? static_cast<int>(*index) : -1;
}

ex::device_state unigd_device::plt_state()
{
  return m_data_store->state();
}

ex::find_results unigd_device::plt_query(int offset, int limit)
{
  return m_data_store->query(offset, limit);
}

std::optional<int> unigd_device::resolve_plot_id(ex::plot_id_t t_id)
{
  if (t_id == ex::plot_id_newest)
  {
    return m_data_store->normalize_index(-1);
  }
  const auto index = m_data_store->find_index(t_id);
  if (!index)
  {
    return std::nullopt;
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
  SEXP* deferred;  // see catch_interrupt()
  std::optional<T> result{};
  bool failed{false};
  bool interrupted{false};
};

template <typename T, typename F, typename D>
SEXP protected_call_try(void* t_data)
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
  if (token == nullptr)
  {
    token = *call->deferred;
  }
  *call->deferred = nullptr;
  if (token != nullptr)
  {
    // Finish the jump: an interrupt ends at the handler below, an R error at
    // R_ToplevelExec(), which has already printed its message.
    R_ContinueUnwind(token);
  }
  return R_NilValue;
}

SEXP protected_call_interrupt(SEXP, void* t_data)
{
  *static_cast<bool*>(t_data) = true;
  return R_NilValue;
}

template <typename T, typename F, typename D>
void protected_call_body(void* t_data)
{
  auto* call = static_cast<protected_call<T, F, D>*>(t_data);
  SEXP conds = PROTECT(Rf_mkString("interrupt"));
  R_tryCatch(&protected_call_try<T, F, D>, call, conds, &protected_call_interrupt,
             &call->interrupted, nullptr, nullptr);
  UNPROTECT(1);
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
std::optional<T> unigd_device::run_protected(F& t_fun, T t_fail)
{
  protected_call<T, F, unigd_device> call{&t_fun, this, &m_deferred_unwind};
  const bool done = R_ToplevelExec(&protected_call_body<T, F, unigd_device>, &call);
  m_deferred_unwind = nullptr;
  if (call.interrupted)
  {
    // Hand the interrupt back to R, which raises it at its next
    // R_CheckUserInterrupt() (on all platforms; Windows also polls UserBreak
    // there).
    R_interrupts_pending = 1;
  }
  // After a jump (interrupt or R error), a result means catch_interrupt()
  // recorded what the task did up to it. Without one the task failed.
  if (call.failed || ((!done || call.interrupted) && !call.result))
  {
    return t_fail;
  }
  return call.result;
}

template <typename T, typename F>
T unigd_device::run_on_r_thread(F t_fun, T t_fail, std::optional<r_wait> t_wait,
                                bool* t_busy)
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

  // Wait semantics: see the *_wait calls in unigd_api_v1.h.
  // Calls that stay deferred (e.g. a long drawing loop) give up: with t_wait
  // at its deadline, without 10 s after the first deferral.
  std::optional<std::chrono::steady_clock::time_point> defer_deadline;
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

std::optional<unigd_device::r_wait> unigd_device::to_r_wait(
    std::optional<std::chrono::milliseconds> t_wait)
{
  if (!t_wait)
  {
    return std::nullopt;
  }
  return r_wait{std::chrono::steady_clock::now() + *t_wait, t_wait->count() > 0};
}

UNIGD_CALL_STATUS unigd_device::api_remove(
    ex::plot_id_t t_id, std::optional<std::chrono::milliseconds> t_wait)
{
  try
  {
    bool busy = false;
    const bool ok = run_on_r_thread(
        [t_id](unigd_device* dev) -> std::optional<bool>
        {
          if (replay_in_progress() || dev->drawing_in_progress())
          {
            return std::nullopt;
          }
          const auto index = dev->resolve_plot_id(t_id);
          if (!index)
          {
            return false;
          }
          // R jumps (interrupts, errors) come after the remove is done.
          return dev->catch_interrupt([&] { return dev->plt_remove(*index); }, true);
        },
        false, to_r_wait(t_wait), &busy);
    return call_status(ok, busy);
  }
  catch (...)
  {
  }
  return UNIGD_CALL_FAILED;
}

UNIGD_CALL_STATUS unigd_device::api_clear(std::optional<std::chrono::milliseconds> t_wait)
{
  try
  {
    bool busy = false;
    const bool ok = run_on_r_thread(
        [](unigd_device* dev) -> std::optional<bool>
        {
          if (replay_in_progress() || dev->drawing_in_progress())
          {
            return std::nullopt;
          }
          // R jumps (in par()) come after the clear is done.
          return dev->catch_interrupt([&] { return dev->plt_clear(); }, true);
        },
        false, to_r_wait(t_wait), &busy);
    return call_status(ok, busy);
  }
  catch (...)
  {
  }
  return UNIGD_CALL_FAILED;
}

bool unigd_device::api_plot_stats(ex::plot_id_t t_id, page_store::page_stats* t_stats)
{
  return m_data_store->stats(t_id, t_stats);
}

std::unique_ptr<ex::render_data> unigd_device::api_render(
    ex::renderer_id_t t_renderer_id, ex::plot_id_t t_plot_id, double t_width,
    double t_height, double t_scale, std::optional<std::chrono::milliseconds> t_wait,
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
    auto renderer = std::make_shared<std::unique_ptr<renderers::render_target>>(
        ren.generator(m_extra_css));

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
         t_scale](unigd_device* dev) -> std::optional<bool>
        {
          if (replay_in_progress())
          {
            return std::nullopt;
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
          return dev->catch_interrupt(
              [&]
              {
                return dev->plt_render(*index, t_width, t_height, renderer->get(),
                                       t_scale);
              },
              false);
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
