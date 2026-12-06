#include "draw_data.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <new>
#include <utility>

namespace unigd
{
namespace renderers
{

// Draw stream format. A record starts with its opcode. Fields are native
// endian and read with memcpy, except the variable payloads of the records
// marked aligned: those records start at an 8-byte boundary (OP_PAD bytes
// fill the gap) and their payload is at a fixed offset, so it can be viewed
// in place.
enum : uint8_t
{
  OP_PAD = 0,
  // Graphics context fields.
  OP_CLIP,      // i32
  OP_COL,       // i32
  OP_FILL,      // i32
  OP_LWD,       // f64
  OP_LTY,       // i32
  OP_LEND,      // i32
  OP_LJOIN,     // i32
  OP_LMITRE,    // f64
  OP_FONT,      // i32 weight, u8 italic, u32 x 3 lengths, family features generic
  OP_FONTSIZE,  // f64
  OP_PATTERN,   // i32 index into the stream's patterns, -1 if none
  OP_MASK,      // i32 index into the stream's masks, -1 if none
  // Runs: u16 count, then count items of f64 fields.
  OP_RECTS = 32,  // x y width height
  OP_CIRCLES,     // x y radius
  OP_LINES,       // x0 y0 x1 y1
  // f64 x y rot hadj width, u32 length, u32 runs, u32 runs bytes, string,
  // runs (u32 begin, u32 end, u32 length, family).
  OP_TEXT,
  // Aligned: u8 pad x 3, u32 n, n points at 8.
  OP_POLYLINE,
  OP_POLYGON,
  // Aligned: u8 winding, u8 pad x 2, u32 npoly, u32 npoints, u32 pad,
  // npoints points at 16, then npoly i32.
  OP_PATH,
  // Aligned: u8 interpolate, u8 pad x 2, i32 w, i32 h, u32 pad, f64 x y width
  // height rot at 16, w * h pixels at 56.
  OP_RASTER,
  // i32 index into the stream's paths.
  OP_STROKE_FILL,
  // i32 index into the stream's groups, f64 xx yx xy yy x0 y0.
  OP_GROUP,
  // i32 index into the stream's glyph runs.
  OP_GLYPHS
};

// Chunk sizes: the first chunk is small, later ones grow with the stream.
constexpr std::size_t first_chunk = 1024;
constexpr std::size_t full_chunk = 64 * 1024;
constexpr std::size_t max_run = 0xFFFF;
constexpr std::size_t text_header = 1 + 5 * 8 + 3 * 4;
constexpr std::size_t raster_header = 56;
constexpr std::size_t stroke_fill_size = 1 + 4;
constexpr std::size_t group_size = 1 + 4 + 6 * 8;
constexpr std::size_t glyphs_size = 1 + 4;

static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ >= 8, "chunks must be 8-byte aligned");

template <typename T>
static inline T read(const uint8_t* t_p)
{
  T v;
  std::memcpy(&v, t_p, sizeof(T));
  return v;
}

template <typename T>
static inline uint8_t* write(uint8_t* t_p, T t_value)
{
  std::memcpy(t_p, &t_value, sizeof(T));
  return t_p + sizeof(T);
}

static inline uint8_t* write(uint8_t* t_p, std::string_view t_str)
{
  if (!t_str.empty())
  {
    std::memcpy(t_p, t_str.data(), t_str.size());
  }
  return t_p + t_str.size();
}

// Bitwise, so -0.0 and NaN payloads are kept.
static inline bool same(double t_a, double t_b)
{
  return std::memcmp(&t_a, &t_b, sizeof(double)) == 0;
}

static inline std::size_t item_size(uint8_t t_op)
{
  return t_op == OP_CIRCLES ? 3 * sizeof(double) : 4 * sizeof(double);
}

static inline std::size_t raster_pixels(int t_w, int t_h)
{
  return (t_w > 0 && t_h > 0) ? static_cast<std::size_t>(t_w) * t_h : 0;
}

static inline bool is_run(uint8_t t_op)
{
  return t_op == OP_RECTS || t_op == OP_CIRCLES || t_op == OP_LINES;
}

// Applies the graphics context record at t_p to t_state, returns its end or
// nullptr if it is not one.
static const uint8_t* read_state(const uint8_t* t_p, DrawState* t_state)
{
  const uint8_t* p = t_p + 1;
  switch (*t_p)
  {
    case OP_CLIP:
      t_state->clip = read<int32_t>(p);
      return p + 4;
    case OP_COL:
      t_state->line.col = read<int32_t>(p);
      return p + 4;
    case OP_FILL:
      t_state->fill = read<int32_t>(p);
      return p + 4;
    case OP_LWD:
      t_state->line.lwd = read<double>(p);
      return p + 8;
    case OP_LTY:
      t_state->line.lty = read<int32_t>(p);
      return p + 4;
    case OP_LEND:
      t_state->line.lend = static_cast<LineInfo::GC_lineend>(read<int32_t>(p));
      return p + 4;
    case OP_LJOIN:
      t_state->line.ljoin = static_cast<LineInfo::GC_linejoin>(read<int32_t>(p));
      return p + 4;
    case OP_LMITRE:
      t_state->line.lmitre = read<double>(p);
      return p + 8;
    case OP_FONT:
    {
      TextFont& f = t_state->font;
      f.weight = read<int32_t>(p);
      f.italic = p[4] != 0;
      const uint32_t n0 = read<uint32_t>(p + 5);
      const uint32_t n1 = read<uint32_t>(p + 9);
      const uint32_t n2 = read<uint32_t>(p + 13);
      const char* s = reinterpret_cast<const char*>(p + 17);
      f.family = std::string_view(s, n0);
      f.features = std::string_view(s + n0, n1);
      f.generic = std::string_view(s + n0 + n1, n2);
      return p + 17 + n0 + n1 + n2;
    }
    case OP_FONTSIZE:
      t_state->fontsize = read<double>(p);
      return p + 8;
    case OP_PATTERN:
      t_state->pattern = read<int32_t>(p);
      return p + 4;
    case OP_MASK:
      t_state->mask = read<int32_t>(p);
      return p + 4;
    default:
      return nullptr;
  }
}

// Size of the draw call record at t_p.
static std::size_t record_size(const uint8_t* t_p)
{
  switch (*t_p)
  {
    case OP_RECTS:
    case OP_CIRCLES:
    case OP_LINES:
      return 3 + read<uint16_t>(t_p + 1) * item_size(*t_p);
    case OP_TEXT:
      return text_header + read<uint32_t>(t_p + 41) + read<uint32_t>(t_p + 49);
    case OP_POLYLINE:
    case OP_POLYGON:
      return 8 + std::size_t{read<uint32_t>(t_p + 4)} * sizeof(gvertex<double>);
    case OP_PATH:
      return 16 + std::size_t{read<uint32_t>(t_p + 8)} * sizeof(gvertex<double>) +
             std::size_t{read<uint32_t>(t_p + 4)} * sizeof(int32_t);
    case OP_RASTER:
      return raster_header +
             raster_pixels(read<int32_t>(t_p + 4), read<int32_t>(t_p + 8)) *
                 sizeof(uint32_t);
    case OP_STROKE_FILL:
      return stroke_fill_size;
    case OP_GROUP:
      return group_size;
    case OP_GLYPHS:
      return glyphs_size;
    default:
      return 0;
  }
}

FontRun FontRuns::iterator::operator*() const
{
  return {
      read<uint32_t>(m_p), read<uint32_t>(m_p + 4),
      std::string_view(reinterpret_cast<const char*>(m_p + 12), read<uint32_t>(m_p + 8))};
}

FontRuns::iterator& FontRuns::iterator::operator++()
{
  m_p += 12 + read<uint32_t>(m_p + 8);
  --m_left;
  return *this;
}

DrawChunk::DrawChunk(std::size_t t_cap)
    : data(static_cast<uint8_t*>(::operator new(t_cap))), cap(t_cap)
{
}

DrawChunk::DrawChunk(const DrawChunk& t_other)
    : data(static_cast<uint8_t*>(::operator new(t_other.cap)))
    , used(t_other.used)
    , cap(t_other.cap)
{
  std::memcpy(data, t_other.data, used);
}

DrawChunk::~DrawChunk()
{
  ::operator delete(data);
}

DrawStream::DrawStream(DrawStream&& t_other) noexcept
{
  *this = std::move(t_other);
}

DrawStream& DrawStream::operator=(DrawStream&& t_other) noexcept
{
  if (this != &t_other)
  {
    m_sealed = std::move(t_other.m_sealed);
    m_tail = std::move(t_other.m_tail);
    m_bytes = t_other.m_bytes;
    m_count = t_other.m_count;
    m_own = t_other.m_own;
    m_defs = t_other.m_defs;
    m_state = t_other.m_state;
    for (int i = 0; i < 3; ++i)
    {
      m_font_names[i] = std::move(t_other.m_font_names[i]);
    }
    m_run_op = t_other.m_run_op;
    m_run_at = t_other.m_run_at;
    m_patterns = std::move(t_other.m_patterns);
    m_pattern_index = std::move(t_other.m_pattern_index);
    m_masks = std::move(t_other.m_masks);
    m_mask_index = std::move(t_other.m_mask_index);
    m_paths = std::move(t_other.m_paths);
    m_path_index = std::move(t_other.m_path_index);
    m_groups = std::move(t_other.m_groups);
    m_group_index = std::move(t_other.m_group_index);
    m_glyph_runs = std::move(t_other.m_glyph_runs);
    m_glyph_run_index = std::move(t_other.m_glyph_run_index);
    t_other.clear();
  }
  return *this;
}

DrawStream DrawStream::clone() const
{
  DrawStream s;
  s.m_sealed = m_sealed;
  if (m_tail)
  {
    s.m_tail.reset(new DrawChunk(*m_tail));
  }
  s.m_bytes = m_bytes;
  s.m_count = m_count;
  s.m_own = m_own;
  s.m_defs = m_defs;
  s.m_state = m_state;
  for (int i = 0; i < 3; ++i)
  {
    s.m_font_names[i] = m_font_names[i];
  }
  s.m_run_op = m_run_op;
  s.m_run_at = m_run_at;
  s.m_patterns = m_patterns;
  s.m_pattern_index = m_pattern_index;
  s.m_masks = m_masks;
  s.m_mask_index = m_mask_index;
  s.m_paths = m_paths;
  s.m_path_index = m_path_index;
  s.m_groups = m_groups;
  s.m_group_index = m_group_index;
  s.m_glyph_runs = m_glyph_runs;
  s.m_glyph_run_index = m_glyph_run_index;
  return s;
}

void DrawStream::clear()
{
  m_sealed.clear();
  m_tail.reset();
  m_bytes = 0;
  m_count = 0;
  m_own = DrawStats();
  m_defs = DrawStats();
  m_state = DrawState();
  for (auto& name : m_font_names)
  {
    name.clear();
  }
  m_run_op = 0;
  m_patterns.clear();
  m_pattern_index.clear();
  m_masks.clear();
  m_mask_index.clear();
  m_paths.clear();
  m_path_index.clear();
  m_groups.clear();
  m_group_index.clear();
  m_glyph_runs.clear();
  m_glyph_run_index.clear();
}

void DrawStream::seal()
{
  m_run_op = 0;
  if (!m_tail)
  {
    return;
  }
  if (m_tail->used > 0)
  {
    // A record that did not fit closed the chunk: keep at most 1/8 unused.
    if (m_tail->cap - m_tail->used > m_tail->cap / 8)
    {
      std::unique_ptr<DrawChunk> exact(new DrawChunk(m_tail->used));
      std::memcpy(exact->data, m_tail->data, m_tail->used);
      exact->used = m_tail->used;
      m_tail = std::move(exact);
    }
    m_sealed.emplace_back(std::move(m_tail));
  }
  m_tail.reset();
}

// Room for t_size bytes at the end of the tail chunk.
uint8_t* DrawStream::reserve(std::size_t t_size)
{
  if (!m_tail || m_tail->cap - m_tail->used < t_size)
  {
    seal();
    const std::size_t cap = std::min(std::max(m_bytes, first_chunk), full_chunk);
    m_tail.reset(new DrawChunk(std::max(cap, t_size)));
  }
  return m_tail->data + m_tail->used;
}

void DrawStream::commit(const uint8_t* t_end)
{
  const auto used = static_cast<std::size_t>(t_end - m_tail->data);
  m_bytes += used - m_tail->used;
  m_tail->used = used;
  // A chunk of one oversized record: copies of the stream should not copy it.
  if (m_tail->cap > full_chunk)
  {
    seal();
  }
}

template <typename T>
void DrawStream::set(uint8_t t_op, T t_value)
{
  uint8_t* p = reserve(1 + sizeof(T));
  *p = t_op;
  commit(write(p + 1, t_value));
  m_run_op = 0;
}

void DrawStream::sync_clip(clip_id_t t_clip)
{
  if (m_state.clip != t_clip)
  {
    m_state.clip = t_clip;
    set<int32_t>(OP_CLIP, t_clip);
  }
}

void DrawStream::sync_col(color_t t_col)
{
  if (m_state.line.col != t_col)
  {
    m_state.line.col = t_col;
    set<int32_t>(OP_COL, t_col);
  }
}

void DrawStream::sync_line(const LineInfo& t_line)
{
  LineInfo& s = m_state.line;
  sync_col(t_line.col);
  if (!same(s.lwd, t_line.lwd))
  {
    s.lwd = t_line.lwd;
    set<double>(OP_LWD, t_line.lwd);
  }
  if (s.lty != t_line.lty)
  {
    s.lty = t_line.lty;
    set<int32_t>(OP_LTY, t_line.lty);
  }
  if (s.lend != t_line.lend)
  {
    s.lend = t_line.lend;
    set<int32_t>(OP_LEND, t_line.lend);
  }
  if (s.ljoin != t_line.ljoin)
  {
    s.ljoin = t_line.ljoin;
    set<int32_t>(OP_LJOIN, t_line.ljoin);
  }
  if (!same(s.lmitre, t_line.lmitre))
  {
    s.lmitre = t_line.lmitre;
    set<double>(OP_LMITRE, t_line.lmitre);
  }
}

// Index of t_ptr in a stream's table, added if it is not there yet.
template <typename T>
static int32_t table_index(std::vector<std::shared_ptr<const T>>& t_table,
                           std::unordered_map<const T*, int32_t>& t_index,
                           const std::shared_ptr<const T>& t_ptr)
{
  const auto it = t_index.find(t_ptr.get());
  if (it != t_index.end())
  {
    return it->second;
  }
  const auto index = static_cast<int32_t>(t_table.size());
  t_table.push_back(t_ptr);
  t_index.emplace(t_ptr.get(), index);
  return index;
}

// What the content of a table entry draws, counted once per stream.
static DrawStats content_stats(const Pattern& t_pattern)
{
  return t_pattern.content ? t_pattern.content->stats() : DrawStats();
}

static DrawStats content_stats(const Mask& t_mask)
{
  return t_mask.content ? t_mask.content->stats() : DrawStats();
}

static DrawStats content_stats(const ClipPath& t_path)
{
  return t_path.outlines.stats();
}

static DrawStats content_stats(const Group& t_group)
{
  DrawStats s;
  if (t_group.destination)
  {
    s += t_group.destination->stats();
  }
  if (t_group.source)
  {
    s += t_group.source->stats();
  }
  return s;
}

static DrawStats content_stats(const GlyphRun&)
{
  return {};  // glyphs count at each use
}

// table_index() that counts the content of entries it adds.
template <typename T>
int32_t DrawStream::use(std::vector<std::shared_ptr<const T>>& t_table,
                        std::unordered_map<const T*, int32_t>& t_index,
                        const std::shared_ptr<const T>& t_ptr)
{
  const std::size_t n = t_table.size();
  const int32_t index = table_index(t_table, t_index, t_ptr);
  if (t_table.size() != n)
  {
    m_defs += content_stats(*t_ptr);
  }
  return index;
}

void DrawStream::sync_fill(color_t t_fill, const pattern_ptr& t_pattern)
{
  if (m_state.fill != t_fill)
  {
    m_state.fill = t_fill;
    set<int32_t>(OP_FILL, t_fill);
  }
  if (t_pattern && m_state.pattern >= 0 && m_patterns[m_state.pattern] == t_pattern)
  {
    return;
  }
  const int32_t index = t_pattern ? use(m_patterns, m_pattern_index, t_pattern) : -1;
  if (m_state.pattern != index)
  {
    m_state.pattern = index;
    set<int32_t>(OP_PATTERN, index);
  }
}

void DrawStream::sync_mask(const mask_ptr& t_mask)
{
  if (t_mask && m_state.mask >= 0 && m_masks[m_state.mask] == t_mask)
  {
    return;
  }
  const int32_t index = t_mask ? use(m_masks, m_mask_index, t_mask) : -1;
  if (m_state.mask != index)
  {
    m_state.mask = index;
    set<int32_t>(OP_MASK, index);
  }
}

void DrawStream::sync_font(const TextFont& t_font, double t_fontsize)
{
  TextFont& f = m_state.font;
  if (f.weight != t_font.weight || f.italic != t_font.italic ||
      m_font_names[0] != t_font.family || m_font_names[1] != t_font.features ||
      m_font_names[2] != t_font.generic)
  {
    f.weight = t_font.weight;
    f.italic = t_font.italic;
    m_font_names[0] = std::string(t_font.family);
    m_font_names[1] = std::string(t_font.features);
    m_font_names[2] = std::string(t_font.generic);
    uint8_t* p = reserve(18 + t_font.family.size() + t_font.features.size() +
                         t_font.generic.size());
    *p = OP_FONT;
    uint8_t* q = write<int32_t>(p + 1, t_font.weight);
    q = write<uint8_t>(q, t_font.italic ? 1 : 0);
    q = write<uint32_t>(q, static_cast<uint32_t>(t_font.family.size()));
    q = write<uint32_t>(q, static_cast<uint32_t>(t_font.features.size()));
    q = write<uint32_t>(q, static_cast<uint32_t>(t_font.generic.size()));
    q = write(q, t_font.family);
    q = write(q, t_font.features);
    commit(write(q, t_font.generic));
    m_run_op = 0;
  }
  if (!same(m_state.fontsize, t_fontsize))
  {
    m_state.fontsize = t_fontsize;
    set<double>(OP_FONTSIZE, t_fontsize);
  }
}

// Appends t_n items to the run record of type t_op the stream ends with, or
// to new ones.
void DrawStream::items(uint8_t t_op, const uint8_t* t_items, std::size_t t_n)
{
  const std::size_t stride = item_size(t_op);
  while (t_n > 0)
  {
    if (m_run_op != t_op)
    {
      uint8_t* p = reserve(3 + stride);
      *p = t_op;
      m_run_at = static_cast<std::size_t>(p + 1 - m_tail->data);
      commit(write<uint16_t>(p + 1, 0));
      m_run_op = t_op;
    }
    uint8_t* count_at = m_tail->data + m_run_at;
    const std::size_t count = read<uint16_t>(count_at);
    const std::size_t k =
        std::min({t_n, (m_tail->cap - m_tail->used) / stride, max_run - count});
    if (k == 0)
    {
      m_run_op = 0;
      continue;
    }
    std::memcpy(m_tail->data + m_tail->used, t_items, k * stride);
    write<uint16_t>(count_at, static_cast<uint16_t>(count + k));
    commit(m_tail->data + m_tail->used + k * stride);
    t_items += k * stride;
    t_n -= k;
  }
}

// Room for a record of t_size bytes, at an 8-byte boundary if t_aligned.
uint8_t* DrawStream::record(std::size_t t_size, bool t_aligned)
{
  uint8_t* p = reserve(t_size + (t_aligned ? 7 : 0));
  if (t_aligned)
  {
    while (reinterpret_cast<std::uintptr_t>(p) % 8 != 0)
    {
      *p++ = OP_PAD;
    }
  }
  m_run_op = 0;
  return p;
}

void DrawStream::copy_record(const uint8_t* t_record, std::size_t t_size, bool t_aligned)
{
  uint8_t* p = record(t_size, t_aligned);
  std::memcpy(p, t_record, t_size);
  commit(p + t_size);
}

void DrawStream::rect(const LineInfo& t_line, color_t t_fill,
                      const pattern_ptr& t_pattern, grect<double> t_rect,
                      const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_line(t_line);
  sync_fill(t_fill, t_pattern);
  const double g[4] = {t_rect.x, t_rect.y, t_rect.width, t_rect.height};
  items(OP_RECTS, reinterpret_cast<const uint8_t*>(g), 1);
  ++m_count;
  ++m_own.rects;
}

void DrawStream::circle(const LineInfo& t_line, color_t t_fill,
                        const pattern_ptr& t_pattern, gvertex<double> t_pos,
                        double t_radius, const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_line(t_line);
  sync_fill(t_fill, t_pattern);
  const double g[3] = {t_pos.x, t_pos.y, t_radius};
  items(OP_CIRCLES, reinterpret_cast<const uint8_t*>(g), 1);
  ++m_count;
  ++m_own.markers;
}

void DrawStream::line(const LineInfo& t_line, gvertex<double> t_orig,
                      gvertex<double> t_dest, const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_line(t_line);
  const double g[4] = {t_orig.x, t_orig.y, t_dest.x, t_dest.y};
  items(OP_LINES, reinterpret_cast<const uint8_t*>(g), 1);
  ++m_count;
  ++m_own.segments;
}

static uint8_t* write_points(uint8_t* t_p, std::size_t t_n, const double* t_x,
                             const double* t_y)
{
  for (std::size_t i = 0; i < t_n; ++i)
  {
    t_p = write(t_p, gvertex<double>{t_x[i], t_y[i]});
  }
  return t_p;
}

void DrawStream::polyline(const LineInfo& t_line, int t_n, const double* t_x,
                          const double* t_y, const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_line(t_line);
  const auto n = static_cast<std::size_t>(std::max(t_n, 0));
  uint8_t* p = record(8 + n * sizeof(gvertex<double>), true);
  p[0] = OP_POLYLINE;
  p[1] = p[2] = p[3] = 0;
  write<uint32_t>(p + 4, static_cast<uint32_t>(n));
  commit(write_points(p + 8, n, t_x, t_y));
  ++m_count;
  ++m_own.paths;
  m_own.vertices += n;
}

void DrawStream::polygon(const LineInfo& t_line, color_t t_fill,
                         const pattern_ptr& t_pattern, int t_n, const double* t_x,
                         const double* t_y, const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_line(t_line);
  sync_fill(t_fill, t_pattern);
  const auto n = static_cast<std::size_t>(std::max(t_n, 0));
  uint8_t* p = record(8 + n * sizeof(gvertex<double>), true);
  p[0] = OP_POLYGON;
  p[1] = p[2] = p[3] = 0;
  write<uint32_t>(p + 4, static_cast<uint32_t>(n));
  commit(write_points(p + 8, n, t_x, t_y));
  ++m_count;
  ++m_own.paths;
  m_own.vertices += n;
}

void DrawStream::path(const LineInfo& t_line, color_t t_fill,
                      const pattern_ptr& t_pattern, int t_npoly, const int* t_nper,
                      const double* t_x, const double* t_y, bool t_winding,
                      const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_line(t_line);
  sync_fill(t_fill, t_pattern);
  const auto npoly = static_cast<std::size_t>(std::max(t_npoly, 0));
  int npoints = 0;
  for (std::size_t i = 0; i < npoly; ++i)
  {
    npoints += t_nper[i];
  }
  const auto n = static_cast<std::size_t>(std::max(npoints, 0));
  uint8_t* p = record(16 + n * sizeof(gvertex<double>) + npoly * sizeof(int32_t), true);
  p[0] = OP_PATH;
  p[1] = t_winding ? 1 : 0;
  p[2] = p[3] = 0;
  write<uint32_t>(p + 4, static_cast<uint32_t>(npoly));
  write<uint32_t>(p + 8, static_cast<uint32_t>(n));
  write<uint32_t>(p + 12, 0);
  uint8_t* q = write_points(p + 16, n, t_x, t_y);
  if (npoly > 0)
  {
    std::memcpy(q, t_nper, npoly * sizeof(int32_t));
  }
  commit(q + npoly * sizeof(int32_t));
  ++m_count;
  ++m_own.paths;
  m_own.vertices += n;
}

void DrawStream::text(color_t t_col, const TextFont& t_font, double t_fontsize,
                      gvertex<double> t_pos, std::string_view t_str, double t_rot,
                      double t_hadj, double t_width, span<FontRun> t_fallback,
                      const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_col(t_col);
  sync_font(t_font, t_fontsize);
  std::size_t runs_size = 0;
  for (const auto& run : t_fallback)
  {
    runs_size += 12 + run.font_family.size();
  }
  uint8_t* p = record(text_header + t_str.size() + runs_size, false);
  p[0] = OP_TEXT;
  const double g[5] = {t_pos.x, t_pos.y, t_rot, t_hadj, t_width};
  std::memcpy(p + 1, g, sizeof(g));
  uint8_t* q = write<uint32_t>(p + 41, static_cast<uint32_t>(t_str.size()));
  q = write<uint32_t>(q, static_cast<uint32_t>(t_fallback.size()));
  q = write<uint32_t>(q, static_cast<uint32_t>(runs_size));
  q = write(q, t_str);
  for (const auto& run : t_fallback)
  {
    q = write<uint32_t>(q, static_cast<uint32_t>(run.begin));
    q = write<uint32_t>(q, static_cast<uint32_t>(run.end));
    q = write<uint32_t>(q, static_cast<uint32_t>(run.font_family.size()));
    q = write(q, run.font_family);
  }
  commit(q);
  ++m_count;
  ++m_own.texts;
  m_own.text_bytes += t_str.size();
}

void DrawStream::raster(const unsigned int* t_raster, gvertex<int> t_wh,
                        grect<double> t_rect, double t_rot, bool t_interpolate,
                        const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  const std::size_t n = raster_pixels(t_wh.x, t_wh.y);
  uint8_t* p = record(raster_header + n * sizeof(uint32_t), true);
  p[0] = OP_RASTER;
  p[1] = t_interpolate ? 1 : 0;
  p[2] = p[3] = 0;
  write<int32_t>(p + 4, t_wh.x);
  write<int32_t>(p + 8, t_wh.y);
  write<uint32_t>(p + 12, 0);
  const double g[5] = {t_rect.x, t_rect.y, t_rect.width, t_rect.height, t_rot};
  std::memcpy(p + 16, g, sizeof(g));
  if (n > 0)
  {
    std::memcpy(p + raster_header, t_raster, n * sizeof(uint32_t));
  }
  commit(p + raster_header + n * sizeof(uint32_t));
  ++m_count;
  ++m_own.rasters;
  m_own.raster_pixels += n;
}

void DrawStream::stroke_fill(const LineInfo& t_line, color_t t_fill,
                             const pattern_ptr& t_pattern, const clip_path_ptr& t_path,
                             const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_line(t_line);
  sync_fill(t_fill, t_pattern);
  uint8_t* p = record(stroke_fill_size, false);
  p[0] = OP_STROKE_FILL;
  commit(write<int32_t>(p + 1, use(m_paths, m_path_index, t_path)));
  ++m_count;
  ++m_own.paths;
}

void DrawStream::group(const group_ptr& t_group, const Transform& t_transform,
                       const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  uint8_t* p = record(group_size, false);
  p[0] = OP_GROUP;
  uint8_t* q = write<int32_t>(p + 1, use(m_groups, m_group_index, t_group));
  const double m[6] = {t_transform.xx, t_transform.yx, t_transform.xy,
                       t_transform.yy, t_transform.x0, t_transform.y0};
  std::memcpy(q, m, sizeof(m));
  commit(q + sizeof(m));
  ++m_count;
  ++m_own.group_uses;
}

void DrawStream::glyphs(color_t t_col, const glyph_run_ptr& t_run, const mask_ptr& t_mask)
{
  sync_mask(t_mask);
  sync_col(t_col);
  uint8_t* p = record(glyphs_size, false);
  p[0] = OP_GLYPHS;
  commit(write<int32_t>(p + 1, use(m_glyph_runs, m_glyph_run_index, t_run)));
  ++m_count;
  ++m_own.glyph_runs;
  m_own.glyphs += t_run->glyphs.size();
  for (const auto& g : t_run->glyphs)
  {
    if (g.outline != nullptr)
    {
      m_own.glyph_points += g.outline->points.size();
      if (!g.outline->raster.empty())
      {
        // bitmap glyph, drawn as an image
        ++m_own.rasters;
        m_own.raster_pixels += static_cast<uint64_t>(g.outline->wh.x) * g.outline->wh.y;
      }
    }
  }
}

void DrawStream::append(DrawStream&& t_src, clip_id_t t_clip)
{
  DrawState s;
  const auto pattern = [&]() -> const pattern_ptr&
  {
    static const pattern_ptr none;
    return s.pattern >= 0 ? t_src.m_patterns[s.pattern] : none;
  };
  const auto mask = [&]() -> const mask_ptr&
  {
    static const mask_ptr none;
    return s.mask >= 0 ? t_src.m_masks[s.mask] : none;
  };
  // Keeps the chunk alive that s.font views.
  std::shared_ptr<const DrawChunk> font_chunk;
  const std::size_t nsealed = t_src.m_sealed.size();
  for (std::size_t i = 0; i <= nsealed; ++i)
  {
    const DrawChunk* c = i < nsealed ? t_src.m_sealed[i].get() : t_src.m_tail.get();
    if (c == nullptr)
    {
      continue;
    }
    const uint8_t* p = c->data;
    const uint8_t* const end = c->data + c->used;
    while (p < end)
    {
      const uint8_t op = *p;
      if (op == OP_PAD)
      {
        ++p;
        continue;
      }
      if (const uint8_t* next = read_state(p, &s))
      {
        if (op == OP_FONT && i < nsealed)
        {
          font_chunk = t_src.m_sealed[i];
        }
        p = next;
        continue;
      }
      const std::size_t size = record_size(p);
      if (size == 0)
      {
        break;  // not reached for streams this file wrote
      }
      sync_clip(t_clip);
      sync_mask(mask());
      switch (op)
      {
        case OP_RECTS:
        case OP_CIRCLES:
          sync_line(s.line);
          sync_fill(s.fill, pattern());
          items(op, p + 3, read<uint16_t>(p + 1));
          break;
        case OP_LINES:
          sync_line(s.line);
          items(op, p + 3, read<uint16_t>(p + 1));
          break;
        case OP_TEXT:
          sync_col(s.line.col);
          sync_font(s.font, s.fontsize);
          copy_record(p, size, false);
          break;
        case OP_POLYLINE:
          sync_line(s.line);
          copy_record(p, size, true);
          break;
        case OP_POLYGON:
        case OP_PATH:
          sync_line(s.line);
          sync_fill(s.fill, pattern());
          copy_record(p, size, true);
          break;
        case OP_RASTER:
          copy_record(p, size, true);
          break;
        case OP_STROKE_FILL:
        {
          sync_line(s.line);
          sync_fill(s.fill, pattern());
          const auto& path = t_src.m_paths[read<int32_t>(p + 1)];
          uint8_t* q = record(size, false);
          q[0] = OP_STROKE_FILL;
          commit(write<int32_t>(q + 1, use(m_paths, m_path_index, path)));
          break;
        }
        case OP_GROUP:
        {
          const auto& group = t_src.m_groups[read<int32_t>(p + 1)];
          uint8_t* q = record(size, false);
          std::memcpy(q, p, size);
          write<int32_t>(q + 1, use(m_groups, m_group_index, group));
          commit(q + size);
          break;
        }
        case OP_GLYPHS:
        {
          sync_col(s.line.col);
          const auto& run = t_src.m_glyph_runs[read<int32_t>(p + 1)];
          uint8_t* q = record(size, false);
          q[0] = OP_GLYPHS;
          commit(write<int32_t>(q + 1, use(m_glyph_runs, m_glyph_run_index, run)));
          break;
        }
        default:
          break;
      }
      p += size;
    }
    if (i < nsealed)
    {
      t_src.m_sealed[i].reset();  // lowers the peak for large buffers
    }
  }
  m_count += t_src.m_count;
  // The content of what both streams use counts once: use() added the
  // entries new here.
  m_own += t_src.m_own;
  t_src.clear();
}

DrawCursor::DrawCursor(const DrawStream& t_stream) : m_stream(&t_stream) {}

bool DrawCursor::next_chunk()
{
  const auto& sealed = m_stream->m_sealed;
  while (m_chunk <= sealed.size())
  {
    const DrawChunk* c =
        m_chunk < sealed.size() ? sealed[m_chunk].get() : m_stream->m_tail.get();
    ++m_chunk;
    if (c != nullptr && c->used > 0)
    {
      m_p = c->data;
      m_end = c->data + c->used;
      return true;
    }
  }
  return false;
}

const DrawCall* DrawCursor::next(DrawViews& t_views)
{
  const DrawState& s = m_state;
  const auto pattern = [&]() -> const Pattern*
  {
    return s.pattern >= 0 ? m_stream->m_patterns[s.pattern].get() : nullptr;
  };
  const auto mask = [&]() -> const Mask*
  {
    return s.mask >= 0 ? m_stream->m_masks[s.mask].get() : nullptr;
  };
  for (;;)
  {
    if (m_left > 0)
    {
      --m_left;
      double g[4];
      std::memcpy(g, m_p, item_size(m_run_op));
      m_p += item_size(m_run_op);
      switch (m_run_op)
      {
        case OP_RECTS:
        {
          Rect& v = t_views.rect;
          v.clip_id = s.clip;
          v.mask = mask();
          v.line = s.line;
          v.fill = s.fill;
          v.pattern = pattern();
          v.rect = {g[0], g[1], g[2], g[3]};
          return &v;
        }
        case OP_CIRCLES:
        {
          Circle& v = t_views.circle;
          v.clip_id = s.clip;
          v.mask = mask();
          v.line = s.line;
          v.fill = s.fill;
          v.pattern = pattern();
          v.pos = {g[0], g[1]};
          v.radius = g[2];
          return &v;
        }
        default:
        {
          Line& v = t_views.line;
          v.clip_id = s.clip;
          v.mask = mask();
          v.line = s.line;
          v.orig = {g[0], g[1]};
          v.dest = {g[2], g[3]};
          return &v;
        }
      }
    }
    if (m_p == m_end && !next_chunk())
    {
      return nullptr;
    }
    const uint8_t* p = m_p;
    const uint8_t op = *p;
    if (op == OP_PAD)
    {
      ++m_p;
      continue;
    }
    if (const uint8_t* next = read_state(p, &m_state))
    {
      m_p = next;
      continue;
    }
    if (is_run(op))
    {
      m_run_op = op;
      m_left = read<uint16_t>(p + 1);
      m_p = p + 3;
      continue;
    }
    m_p = p + record_size(p);
    switch (op)
    {
      case OP_TEXT:
      {
        Text& v = t_views.text;
        double g[5];
        std::memcpy(g, p + 1, sizeof(g));
        const uint32_t len = read<uint32_t>(p + 41);
        const uint8_t* str = p + text_header;
        v.clip_id = s.clip;
        v.mask = mask();
        v.col = s.line.col;
        v.pos = {g[0], g[1]};
        v.rot = g[2];
        v.hadj = g[3];
        v.str = std::string_view(reinterpret_cast<const char*>(str), len);
        v.text = {s.font.weight,  s.font.features,
                  s.font.family,  s.fontsize,
                  s.font.italic,  g[4],
                  s.font.generic, FontRuns(str + len, read<uint32_t>(p + 45))};
        return &v;
      }
      case OP_POLYLINE:
      {
        Polyline& v = t_views.polyline;
        v.clip_id = s.clip;
        v.mask = mask();
        v.line = s.line;
        v.points = {reinterpret_cast<const gvertex<double>*>(p + 8),
                    read<uint32_t>(p + 4)};
        return &v;
      }
      case OP_POLYGON:
      {
        Polygon& v = t_views.polygon;
        v.clip_id = s.clip;
        v.mask = mask();
        v.line = s.line;
        v.fill = s.fill;
        v.pattern = pattern();
        v.points = {reinterpret_cast<const gvertex<double>*>(p + 8),
                    read<uint32_t>(p + 4)};
        return &v;
      }
      case OP_PATH:
      {
        Path& v = t_views.path;
        const uint32_t npoly = read<uint32_t>(p + 4);
        const uint32_t n = read<uint32_t>(p + 8);
        v.clip_id = s.clip;
        v.mask = mask();
        v.line = s.line;
        v.fill = s.fill;
        v.pattern = pattern();
        v.points = {reinterpret_cast<const gvertex<double>*>(p + 16), n};
        v.nper = {reinterpret_cast<const int*>(p + 16 + n * sizeof(gvertex<double>)),
                  npoly};
        v.winding = p[1] != 0;
        return &v;
      }
      case OP_RASTER:
      {
        Raster& v = t_views.raster;
        double g[5];
        std::memcpy(g, p + 16, sizeof(g));
        v.clip_id = s.clip;
        v.mask = mask();
        v.wh = {read<int32_t>(p + 4), read<int32_t>(p + 8)};
        v.raster = {reinterpret_cast<const unsigned int*>(p + raster_header),
                    raster_pixels(v.wh.x, v.wh.y)};
        v.rect = {g[0], g[1], g[2], g[3]};
        v.rot = g[4];
        v.interpolate = p[1] != 0;
        return &v;
      }
      case OP_STROKE_FILL:
      {
        StrokeFill& v = t_views.stroke_fill;
        v.clip_id = s.clip;
        v.mask = mask();
        v.line = s.line;
        v.fill = s.fill;
        v.pattern = pattern();
        v.path = m_stream->m_paths[read<int32_t>(p + 1)].get();
        return &v;
      }
      case OP_GROUP:
      {
        GroupUse& v = t_views.use;
        double m[6];
        std::memcpy(m, p + 5, sizeof(m));
        v.clip_id = s.clip;
        v.mask = mask();
        v.group = m_stream->m_groups[read<int32_t>(p + 1)].get();
        v.transform = {m[0], m[1], m[2], m[3], m[4], m[5]};
        return &v;
      }
      case OP_GLYPHS:
      {
        Glyphs& v = t_views.glyphs;
        v.clip_id = s.clip;
        v.mask = mask();
        v.col = s.line.col;
        v.run = m_stream->m_glyph_runs[read<int32_t>(p + 1)].get();
        return &v;
      }
      default:
        // Not reached for streams this file wrote.
        m_p = m_end;
        break;
    }
  }
}

void Text::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Circle::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Line::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Rect::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Polyline::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Polygon::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Path::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Raster::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void StrokeFill::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void GroupUse::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

void Glyphs::visit(draw_call_visitor* t_visitor) const
{
  t_visitor->visit(this);
}

Page Page::clone() const
{
  Page p(id, size);
  p.fill = fill;
  p.incomplete = incomplete;
  p.cps = cps;
  p.current_clip = current_clip;
  p.dcs = dcs.clone();
  p.m_clip_stats = m_clip_stats;
  return p;
}

Page::Page(page_id_t t_id, gvertex<double> t_size) : id(t_id), size(t_size), dcs(), cps()
{
  clip({0, 0, size.x, size.y});
}

void Page::put(DrawStream&& t_dcs)
{
  incomplete = false;
  dcs.append(std::move(t_dcs), current_clip);
}

void Page::clear()
{
  incomplete = false;
  dcs.clear();
  cps.clear();
  current_clip = 0;
  m_clip_stats = DrawStats();
  clip({0, 0, size.x, size.y});
}

void Page::clip(grect<double> t_rect)
{
  if (cps.empty() || !cps[current_clip].equals(t_rect))
  {
    current_clip = static_cast<clip_id_t>(cps.size());
    cps.emplace_back(Clip{current_clip, t_rect});
  }
}

void Page::clip(const clip_path_ptr& t_path)
{
  for (const auto& cp : cps)
  {
    if (cp.path == t_path)
    {
      current_clip = cp.id;
      return;
    }
  }
  current_clip = static_cast<clip_id_t>(cps.size());
  cps.emplace_back(Clip{current_clip, {0, 0, size.x, size.y}, t_path});
  if (t_path)
  {
    m_clip_stats += content_stats(*t_path);
  }
}

}  // namespace renderers

}  // namespace unigd
