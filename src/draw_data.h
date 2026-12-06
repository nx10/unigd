#ifndef __UNIGD_DRAW_DATA_H__
#define __UNIGD_DRAW_DATA_H__

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "geom.h"

// Do not include any R headers here !

namespace unigd
{
namespace renderers
{

namespace color
{
constexpr color_t red_offset{0};
constexpr color_t green_offset{8};
constexpr color_t blue_offset{16};
constexpr color_t alpha_offset{24};

constexpr color_t byte_mask{0xFF};
constexpr color_t blue_mask{byte_mask << blue_offset};
constexpr color_t green_mask{byte_mask << green_offset};
constexpr color_t red_mask{byte_mask << red_offset};
constexpr color_t alpha_mask{byte_mask << alpha_offset};

constexpr color_t rgb(color_t r, color_t g, color_t b)
{
  return ((r << red_offset) | (g << green_offset) | (b << blue_offset) | alpha_mask);
}

constexpr color_t rgba(color_t r, color_t g, color_t b, color_t a)
{
  return ((r << red_offset) | (g << green_offset) | (b << blue_offset) |
          (a << alpha_offset));
}

constexpr color_t red(color_t x)
{
  return (x >> red_offset) & byte_mask;
}

constexpr color_t green(color_t x)
{
  return (x >> green_offset) & byte_mask;
}

constexpr color_t blue(color_t x)
{
  return (x >> blue_offset) & byte_mask;
}

constexpr color_t alpha(color_t x)
{
  return (x >> alpha_offset) & byte_mask;
}

constexpr bool opaque(color_t x)
{
  return alpha(x) == byte_mask;
}

constexpr bool transparent(color_t x)
{
  return alpha(x) == 0;
}

constexpr bool tranwhite(color_t x)
{
  return x == rgba(byte_mask, byte_mask, byte_mask, 0);
}

constexpr double byte_frac(color_t x)
{
  return x / static_cast<double>(byte_mask);
}

constexpr double red_frac(color_t x)
{
  return byte_frac(red(x));
}

constexpr double green_frac(color_t x)
{
  return byte_frac(green(x));
}

constexpr double blue_frac(color_t x)
{
  return byte_frac(blue(x));
}

constexpr double alpha_frac(color_t x)
{
  return byte_frac(alpha(x));
}
}  // namespace color

using clip_id_t = int;
using page_id_t = uint32_t;

// Data

struct LineInfo
{
  static const int TY_BLANK = 0;
  static const int TY_SOLID = -1;

  enum GC_lineend
  {
    GC_ROUND_CAP = 1,
    GC_BUTT_CAP = 2,
    GC_SQUARE_CAP = 3
  };

  enum GC_linejoin
  {
    GC_ROUND_JOIN = 1,
    GC_MITRE_JOIN = 2,
    GC_BEVEL_JOIN = 3
  };

  enum LTY
  {
    BLANK = -1,
    SOLID = 0,
    DASHED = 4 + (4 << 4),
    DOTTED = 1 + (3 << 4),
    DOTDASH = 1 + (3 << 4) + (4 << 8) + (3 << 12),
    LONGDASH = 7 + (3 << 4),
    TWODASH = 2 + (2 << 4) + (6 << 8) + (2 << 12)
  };

  color_t col;
  double lwd;
  int lty;
  GC_lineend lend;
  GC_linejoin ljoin;
  double lmitre;
};

// Fixed-size view of contiguous elements (std::span is C++20).
template <class T>
class span
{
 public:
  span() = default;

  span(const T* t_data, std::size_t t_size) : m_data(t_data), m_size(t_size) {}

  const T* begin() const { return m_data; }

  const T* end() const { return m_data + m_size; }

  const T* data() const { return m_data; }

  std::size_t size() const { return m_size; }

  bool empty() const { return m_size == 0; }

  const T& operator[](std::size_t t_i) const { return m_data[t_i]; }

 private:
  const T* m_data{nullptr};
  std::size_t m_size{0};
};

// Byte range of a text string that the main font cannot draw.
struct FontRun
{
  std::size_t begin;
  std::size_t end;
  std::string_view font_family;
};

// The fallback runs of a text, decoded from the draw stream on iteration.
class FontRuns
{
 public:
  class iterator
  {
   public:
    iterator(const uint8_t* t_p, uint32_t t_left) : m_p(t_p), m_left(t_left) {}

    FontRun operator*() const;
    iterator& operator++();

    bool operator!=(const iterator& t_other) const { return m_left != t_other.m_left; }

   private:
    const uint8_t* m_p;
    uint32_t m_left;
  };

  FontRuns() = default;

  FontRuns(const uint8_t* t_data, uint32_t t_size) : m_data(t_data), m_size(t_size) {}

  iterator begin() const { return {m_data, m_size}; }

  iterator end() const { return {nullptr, 0}; }

  std::size_t size() const { return m_size; }

  bool empty() const { return m_size == 0; }

 private:
  const uint8_t* m_data{nullptr};
  uint32_t m_size{0};
};

struct TextInfo
{
  int weight;
  std::string_view features;
  std::string_view font_family;
  double fontsize;
  bool italic;
  double txtwidth_px;
  // CSS generic family to fall back on, may be empty
  std::string_view font_generic;
  // Ranges to draw with a fallback font (renderers without font fallback)
  FontRuns fallback;
};

// Font of a text as the device resolved it.
struct TextFont
{
  int weight;
  bool italic;
  std::string_view family;
  std::string_view features;
  std::string_view generic;
};

// Draw calls. They are views decoded from a page's draw stream while a
// renderer visits them (see DrawCursor), valid while the page lives.

class Page;
class Pattern;
class ClipPath;
class Mask;
class Group;
class DrawCall;
class Rect;
class Text;
class Circle;
class Line;
class Polyline;
class Polygon;
class Path;
class Raster;
class StrokeFill;
class GroupUse;
class Glyphs;

struct draw_call_visitor
{
  virtual void visit(const Rect* t_rect) = 0;
  virtual void visit(const Text* t_text) = 0;
  virtual void visit(const Circle* t_circle) = 0;
  virtual void visit(const Line* t_line) = 0;
  virtual void visit(const Polyline* t_polyline) = 0;
  virtual void visit(const Polygon* t_polygon) = 0;
  virtual void visit(const Path* t_path) = 0;
  virtual void visit(const Raster* t_raster) = 0;
  virtual void visit(const StrokeFill* t_stroke_fill) = 0;
  virtual void visit(const GroupUse* t_use) = 0;
  virtual void visit(const Glyphs* t_glyphs) = 0;
};

class DrawCall
{
 public:
  virtual ~DrawCall() = default;
  virtual void visit(draw_call_visitor* t_visitor) const = 0;

  clip_id_t clip_id = 0;
  const Mask* mask = nullptr;  // masks the draw call if set
};

class Text : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  color_t col;
  gvertex<double> pos;
  double rot, hadj;
  std::string_view str;
  TextInfo text;
};

class Circle : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  LineInfo line;
  color_t fill;
  const Pattern* pattern;  // overrides fill if set
  gvertex<double> pos;
  double radius;
};

class Line : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  LineInfo line;
  gvertex<double> orig, dest;
};

class Rect : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  LineInfo line;
  color_t fill;
  const Pattern* pattern;  // overrides fill if set
  grect<double> rect;
};

class Polyline : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  LineInfo line;
  span<gvertex<double>> points;
};

class Polygon : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  LineInfo line;
  color_t fill;
  const Pattern* pattern;  // overrides fill if set
  span<gvertex<double>> points;
};

class Path : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  LineInfo line;
  color_t fill;
  const Pattern* pattern;  // overrides fill if set
  span<gvertex<double>> points;
  span<int> nper;
  bool winding;
};

class Raster : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  span<unsigned int> raster;
  gvertex<int> wh;
  grect<double> rect;
  double rot;
  bool interpolate;
};

// Affine transformation in Cairo's order: x' = xx x + xy y + x0,
// y' = yx x + yy y + y0.
struct Transform
{
  double xx, yx, xy, yy, x0, y0;
};

// The outlines of a path (stroke(), fill() and fillStroke(), R >= 4.2),
// stroked with line and filled with the path's rule, as R's Cairo device
// draws a path: like a Path draw call, so a transparent line or fill draws
// nothing.
class StrokeFill : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  LineInfo line;
  color_t fill;
  const Pattern* pattern;  // overrides fill if set
  const ClipPath* path;
};

// A group drawn with a transformation (useGroup(), R >= 4.2).
class GroupUse : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  const Group* group;
  Transform transform;
};

// The outline of a glyph (R >= 4.3) for a font size of 1 bigpt, with y down
// and the glyph's origin at 0: contours of lines and quadratic and cubic
// Bezier curves, each closed. A glyph without outlines (a bitmap glyph, such
// as a colour emoji) has an image instead, for one size and colour.
class GlyphOutline
{
 public:
  enum Op : uint8_t
  {
    MOVE,  // 1 point, starts a contour
    LINE,  // 1 point
    QUAD,  // 2 points: control, end
    CUBIC  // 3 points: 2 controls, end
  };

  std::vector<uint8_t> ops{};
  std::vector<gvertex<double>> points{};
  // Largest distance of a point from the origin.
  double radius{0};

  // Bitmap glyphs: the image (R colours, by row), and the box it covers
  // (bigpts, unrotated, y down) relative to the glyph's origin.
  std::vector<unsigned int> raster{};
  gvertex<int> wh{0, 0};
  grect<double> box{0, 0, 0, 0};
};

// An axis of a variable font (wght, wdth, ...) and its value.
struct FontVariation
{
  std::string axis;
  double value;
};

// The font of a glyph run as R gives it (R >= 4.3): a file and the index of
// the font in it, with the family, weight and style R reports, and the
// values of variable font axes (R >= 4.6).
class GlyphFace
{
 public:
  std::string file{};
  int index{0};
  std::string family{};
  double weight{400};
  // Values as in R_ext/GraphicsEngine.h: 1 normal, 2 italic, 3 oblique.
  int style{1};
  std::vector<FontVariation> variations{};
};

struct Glyph
{
  uint32_t id;
  gvertex<double> pos;          // origin of the glyph
  const GlyphOutline* outline;  // null if the font gave none
};

// A run of glyphs of one font, size and rotation (R >= 4.3, glyph()): glyph
// IDs at positions, each rotated by rot degrees (anticlockwise) about its
// origin. Their outlines were taken from the font when R drew them. Shared
// and unchanged once recorded.
class GlyphRun
{
 public:
  std::shared_ptr<const GlyphFace> face{};
  double size{12};  // bigpts
  double rot{0};
  std::vector<Glyph> glyphs{};
  // The outlines the glyphs point to.
  std::vector<std::shared_ptr<const GlyphOutline>> outlines{};
};

// A glyph run drawn in a colour.
class Glyphs : public DrawCall
{
 public:
  void visit(draw_call_visitor* t_visitor) const override;

  color_t col;
  const GlyphRun* run;
};

using clip_path_ptr = std::shared_ptr<const ClipPath>;

// A clip region: a rectangle, or a clipping path that replaces it (as in R's
// Cairo device, where setting either one resets the other). The rect of a
// path clip is the page, for renderers and clients without clipping paths.
class Clip
{
 public:
  inline bool equals(const grect<double>& t_rect) const
  {
    return !path && rect_equals(t_rect, rect, 0.01);
  }

  clip_id_t id;
  grect<double> rect;
  clip_path_ptr path{};
};

// Graphics context fields a draw stream tracks. Each draw call record syncs
// exactly the fields its view class has, so a view never carries a field
// that was not written for it.
struct DrawState
{
  clip_id_t clip{0};
  LineInfo line{color::rgba(0, 0, 0, 255), 1.0, LineInfo::SOLID, LineInfo::GC_ROUND_CAP,
                LineInfo::GC_ROUND_JOIN,   10.0};
  color_t fill{0};
  // Index of the fill pattern in the stream's patterns, -1 if none.
  int32_t pattern{-1};
  // Index of the mask in the stream's masks, -1 if none.
  int32_t mask{-1};
  TextFont font{400, false, {}, {}, {}};
  double fontsize{12.0};
};

// Counts of what a draw stream draws, kept as it is recorded, so clients can
// estimate what rendering it costs (httpgd picks SVG or PNG by them). The
// content of patterns, masks, groups and stroked and filled paths counts once
// per stream, when the stream first uses it (nested reuse counts again); a
// page adds its clipping paths (Page::stats()). Glyph runs count at every
// use, bitmap glyphs also as rasters.
struct DrawStats
{
  uint64_t markers{0};  // circles
  uint64_t rects{0};
  uint64_t segments{0};  // lines
  uint64_t paths{0};     // polylines, polygons, paths, stroked and filled paths
  uint64_t vertices{0};  // points of polylines, polygons and paths
  uint64_t texts{0};
  uint64_t text_bytes{0};
  uint64_t glyph_runs{0};
  uint64_t glyphs{0};
  uint64_t glyph_points{0};  // points of the glyphs' outlines
  uint64_t rasters{0};
  uint64_t raster_pixels{0};
  uint64_t group_uses{0};

  DrawStats& operator+=(const DrawStats& t_other)
  {
    markers += t_other.markers;
    rects += t_other.rects;
    segments += t_other.segments;
    paths += t_other.paths;
    vertices += t_other.vertices;
    texts += t_other.texts;
    text_bytes += t_other.text_bytes;
    glyph_runs += t_other.glyph_runs;
    glyphs += t_other.glyphs;
    glyph_points += t_other.glyph_points;
    rasters += t_other.rasters;
    raster_pixels += t_other.raster_pixels;
    group_uses += t_other.group_uses;
    return *this;
  }
};

inline DrawStats operator+(DrawStats t_a, const DrawStats& t_b)
{
  return t_a += t_b;
}

using pattern_ptr = std::shared_ptr<const Pattern>;
using mask_ptr = std::shared_ptr<const Mask>;
using group_ptr = std::shared_ptr<const Group>;
using glyph_run_ptr = std::shared_ptr<const GlyphRun>;

// Storage unit of a draw stream. Records never span chunks.
struct DrawChunk
{
  explicit DrawChunk(std::size_t t_cap);
  DrawChunk(const DrawChunk& t_other);
  DrawChunk& operator=(const DrawChunk&) = delete;
  ~DrawChunk();

  uint8_t* data;  // 8-byte aligned
  std::size_t used{0};
  std::size_t cap;
};

// The draw calls of a page as a byte stream of records: one that sets a
// graphics context field where it changes, then one per draw call with its
// geometry. Consecutive circles, rects or lines without a change between
// them share a record. Full chunks are immutable and shared by copies.
// Fills can reference a pattern, draw calls a mask, paths and group uses
// their outlines and group, and glyph draw calls their run: the stream holds
// the patterns, masks, paths, groups and glyph runs its records use, by
// index.
class DrawStream
{
 public:
  DrawStream() = default;
  DrawStream(const DrawStream&) = delete;
  DrawStream& operator=(const DrawStream&) = delete;
  // The source is left empty.
  DrawStream(DrawStream&& t_other) noexcept;
  DrawStream& operator=(DrawStream&& t_other) noexcept;

  // Copy that shares the full chunks.
  DrawStream clone() const;

  // t_pattern (may be null) overrides t_fill. t_mask (may be null) masks the
  // draw call.
  void rect(const LineInfo& t_line, color_t t_fill, const pattern_ptr& t_pattern,
            grect<double> t_rect, const mask_ptr& t_mask);
  void circle(const LineInfo& t_line, color_t t_fill, const pattern_ptr& t_pattern,
              gvertex<double> t_pos, double t_radius, const mask_ptr& t_mask);
  void line(const LineInfo& t_line, gvertex<double> t_orig, gvertex<double> t_dest,
            const mask_ptr& t_mask);
  void polyline(const LineInfo& t_line, int t_n, const double* t_x, const double* t_y,
                const mask_ptr& t_mask);
  void polygon(const LineInfo& t_line, color_t t_fill, const pattern_ptr& t_pattern,
               int t_n, const double* t_x, const double* t_y, const mask_ptr& t_mask);
  void path(const LineInfo& t_line, color_t t_fill, const pattern_ptr& t_pattern,
            int t_npoly, const int* t_nper, const double* t_x, const double* t_y,
            bool t_winding, const mask_ptr& t_mask);
  void text(color_t t_col, const TextFont& t_font, double t_fontsize,
            gvertex<double> t_pos, std::string_view t_str, double t_rot, double t_hadj,
            double t_width, span<FontRun> t_fallback, const mask_ptr& t_mask);
  void raster(const unsigned int* t_raster, gvertex<int> t_wh, grect<double> t_rect,
              double t_rot, bool t_interpolate, const mask_ptr& t_mask);
  void stroke_fill(const LineInfo& t_line, color_t t_fill, const pattern_ptr& t_pattern,
                   const clip_path_ptr& t_path, const mask_ptr& t_mask);
  void group(const group_ptr& t_group, const Transform& t_transform,
             const mask_ptr& t_mask);
  void glyphs(color_t t_col, const glyph_run_ptr& t_run, const mask_ptr& t_mask);

  // Moves the draw calls of t_src (which has no clip records) to the end, in
  // clip t_clip.
  void append(DrawStream&& t_src, clip_id_t t_clip);
  void clear();

  // Number of draw calls.
  std::size_t size() const { return m_count; }

  bool empty() const { return m_count == 0; }

  // What the stream draws, with the content of what it uses.
  DrawStats stats() const { return m_own + m_defs; }

  // The patterns the fills of this stream use.
  const std::vector<pattern_ptr>& patterns() const { return m_patterns; }

  // The masks the draw calls of this stream use.
  const std::vector<mask_ptr>& masks() const { return m_masks; }

  // The outlines its stroke and fill paths draw.
  const std::vector<clip_path_ptr>& paths() const { return m_paths; }

  // The groups it uses.
  const std::vector<group_ptr>& groups() const { return m_groups; }

 private:
  friend class DrawCursor;

  std::vector<std::shared_ptr<const DrawChunk>> m_sealed{};
  std::unique_ptr<DrawChunk> m_tail{};
  std::size_t m_bytes{0};
  std::size_t m_count{0};
  // Counts of the draw calls, and of the content of the patterns, masks,
  // paths and groups in the tables.
  DrawStats m_own{};
  DrawStats m_defs{};

  // The fields as the records so far set them. The font views m_font_names.
  DrawState m_state{};
  std::string m_font_names[3]{};
  // Opcode of the run record the tail ends with (0 if none), and the offset
  // of its count.
  uint8_t m_run_op{0};
  std::size_t m_run_at{0};
  std::vector<pattern_ptr> m_patterns{};
  std::unordered_map<const Pattern*, int32_t> m_pattern_index{};
  std::vector<mask_ptr> m_masks{};
  std::unordered_map<const Mask*, int32_t> m_mask_index{};
  std::vector<clip_path_ptr> m_paths{};
  std::unordered_map<const ClipPath*, int32_t> m_path_index{};
  std::vector<group_ptr> m_groups{};
  std::unordered_map<const Group*, int32_t> m_group_index{};
  std::vector<glyph_run_ptr> m_glyph_runs{};
  std::unordered_map<const GlyphRun*, int32_t> m_glyph_run_index{};

  uint8_t* reserve(std::size_t t_size);
  void commit(const uint8_t* t_end);
  void seal();
  template <typename T>
  void set(uint8_t t_op, T t_value);
  void sync_clip(clip_id_t t_clip);
  void sync_col(color_t t_col);
  void sync_line(const LineInfo& t_line);
  void sync_fill(color_t t_fill, const pattern_ptr& t_pattern);
  void sync_font(const TextFont& t_font, double t_fontsize);
  void sync_mask(const mask_ptr& t_mask);
  template <typename T>
  int32_t use(std::vector<std::shared_ptr<const T>>& t_table,
              std::unordered_map<const T*, int32_t>& t_index,
              const std::shared_ptr<const T>& t_ptr);
  void items(uint8_t t_op, const uint8_t* t_items, std::size_t t_n);
  uint8_t* record(std::size_t t_size, bool t_aligned);
  void copy_record(const uint8_t* t_record, std::size_t t_size, bool t_aligned);
};

// Views of each draw call type, filled by DrawCursor::next().
struct DrawViews
{
  Rect rect;
  Text text;
  Circle circle;
  Line line;
  Polyline polyline;
  Polygon polygon;
  Path path;
  Raster raster;
  StrokeFill stroke_fill;
  GroupUse use;
  Glyphs glyphs;
};

// Forward pass over the draw calls of a stream.
class DrawCursor
{
 public:
  explicit DrawCursor(const DrawStream& t_stream);

  // The next draw call as a view in t_views, nullptr at the end. The view
  // stays valid until the next call that decodes into the same t_views.
  const DrawCall* next(DrawViews& t_views);

 private:
  const DrawStream* m_stream;
  std::size_t m_chunk{0};
  const uint8_t* m_p{nullptr};
  const uint8_t* m_end{nullptr};
  // Items left in the current run record, and its opcode.
  uint32_t m_left{0};
  uint8_t m_run_op{0};
  DrawState m_state{};

  bool next_chunk();
};

template <typename F>
void for_each_draw_call(const DrawStream& t_stream, F&& t_fun)
{
  DrawViews views;
  DrawCursor cursor(t_stream);
  while (const DrawCall* dc = cursor.next(views))
  {
    t_fun(*dc);
  }
}

class Page
{
 public:
  Page(page_id_t t_id, gvertex<double> t_size);

  Page(const Page&) = delete;
  Page& operator=(Page&) = delete;
  Page& operator=(const Page&) = delete;

  Page(Page&&) = default;
  Page& operator=(Page&&) = default;

  // Copy that shares the full chunks of the draw stream.
  Page clone() const;

  // What the page draws: its draw stream and its clipping paths.
  DrawStats stats() const { return dcs.stats() + m_clip_stats; }

  // Moves the draw calls of t_dcs to the page, in the current clip.
  void put(DrawStream&& t_dcs);
  void clear();
  void clip(grect<double> t_rect);
  // Clips to t_path. A path the page clipped to before keeps its clip.
  void clip(const clip_path_ptr& t_path);

  page_id_t id;
  gvertex<double> size;
  color_t fill;
  // A replay was interrupted: replay again before rendering it. Drawing on
  // the page resets it (as R, which does not replay again by itself).
  bool incomplete{false};

  DrawStream dcs;
  std::vector<Clip> cps;
  // Index of the current clip in cps.
  clip_id_t current_clip{0};

 private:
  // Counts of the outlines of the clipping paths in cps.
  DrawStats m_clip_stats{};
};

struct GradientStop
{
  double offset;
  color_t col;
};

// A fill pattern as R defines it (R >= 4.1), in device coordinates. It does
// not change once recorded, so streams and their copies share it.
class Pattern
{
 public:
  // Values as in R_ext/GraphicsEngine.h.
  enum Type
  {
    LINEAR_GRADIENT = 1,
    RADIAL_GRADIENT = 2,
    TILING = 3
  };

  enum Extend
  {
    PAD = 1,
    REPEAT = 2,
    REFLECT = 3,
    NONE = 4
  };

  Type type{LINEAR_GRADIENT};
  Extend extend{PAD};
  // Gradients: from p1 to p2; radial ones from the circle of radius r1 at p1
  // to the circle of radius r2 at p2.
  gvertex<double> p1{0, 0}, p2{0, 0};
  double r1{0}, r2{0};
  std::vector<GradientStop> stops{};
  // Tiling patterns: the tile, and what R drew for it as a page of the
  // device's size without background.
  grect<double> tile{0, 0, 0, 0};
  std::unique_ptr<Page> content{};
};

// A mask as R defines it (R >= 4.1): what its function drew, as a page of the
// device's size without background (like the content of a tiling pattern).
// The alpha of the content, or its luminance for luminance masks (R >= 4.2),
// masks each draw call that uses it. Shared and unchanged once recorded.
class Mask
{
 public:
  bool luminance{false};
  std::unique_ptr<Page> content{};
};

// A group as R defines it (R >= 4.2): what its source drew, composited with
// op onto what its destination drew (if any), each as a page of the device's
// size without background. As in R's Cairo device, the destination is drawn
// with "over", then each fill and stroke of the source with op. Shared and
// unchanged once recorded.
class Group
{
 public:
  // Values as in R_ext/GraphicsEngine.h.
  enum Op
  {
    CLEAR = 1,
    SOURCE,
    OVER,
    IN,
    OUT,
    ATOP,
    DEST,
    DEST_OVER,
    DEST_IN,
    DEST_OUT,
    DEST_ATOP,
    XOR,
    ADD,
    SATURATE,
    MULTIPLY,
    SCREEN,
    OVERLAY,
    DARKEN,
    LIGHTEN,
    COLOR_DODGE,
    COLOR_BURN,
    HARD_LIGHT,
    SOFT_LIGHT,
    DIFFERENCE,
    EXCLUSION
  };

  Op op{OVER};
  std::unique_ptr<Page> destination{};  // null if none
  std::unique_ptr<Page> source{};
};

// A clipping path (R >= 4.1), or the path of stroke(), fill() or
// fillStroke() (R >= 4.2), in device coordinates: the outlines of what its
// function drew, with one fill rule, as R's Cairo device appends them to one
// path. Rects are recorded as polygons in the order of their corners (which
// the winding rule depends on), polylines as open outlines (filled as if
// closed), and lines too in stroked and filled paths (in clipping paths they
// have no area). Glyphs add their outlines as polygons, as R's Cairo device
// adds glyph paths; text and rasters add nothing. Shared and unchanged once
// recorded.
class ClipPath
{
 public:
  bool winding{true};
  DrawStream outlines{};
};

// The pages of t_group that a renderer without its operator draws, in this
// order and with "over" (exact if the source draws one shape): the
// destination (if any) and the source, except that clear draws neither (but
// the destination if the source draws nothing), source only the source, dest
// only the destination, and dest.over the source first. Pages not to draw
// are null.
inline void fallback_layers(const Group& t_group, const Page** t_dst, const Page** t_src)
{
  *t_dst = t_group.destination.get();
  *t_src = t_group.source.get();
  const bool src_draws = *t_src != nullptr && !(*t_src)->dcs.empty();
  switch (t_group.op)
  {
    case Group::CLEAR:
      *t_src = nullptr;
      if (src_draws)
      {
        *t_dst = nullptr;
      }
      break;
    case Group::SOURCE:
      *t_dst = nullptr;
      break;
    case Group::DEST:
      *t_src = nullptr;
      break;
    case Group::DEST_OVER:
      std::swap(*t_dst, *t_src);
      break;
    default:
      break;
  }
}

// Visits the outlines of t_path: t_circle(center, radius), and
// t_poly(points, closed) for each polygon, polyline and subpath of a path.
template <typename CircleFn, typename PolyFn>
void for_each_outline(const ClipPath& t_path, CircleFn&& t_circle, PolyFn&& t_poly)
{
  struct visitor : draw_call_visitor
  {
    CircleFn& circle;
    PolyFn& poly;

    visitor(CircleFn& t_c, PolyFn& t_p) : circle(t_c), poly(t_p) {}

    void visit(const Rect*) override {}

    void visit(const Text*) override {}

    void visit(const Raster*) override {}

    void visit(const StrokeFill*) override {}

    void visit(const GroupUse*) override {}

    void visit(const Glyphs*) override {}

    void visit(const Circle* t_dc) override { circle(t_dc->pos, t_dc->radius); }

    void visit(const Line* t_dc) override
    {
      const gvertex<double> points[2] = {t_dc->orig, t_dc->dest};
      poly(span<gvertex<double>>(points, 2), false);
    }

    void visit(const Polyline* t_dc) override { poly(t_dc->points, false); }

    void visit(const Polygon* t_dc) override { poly(t_dc->points, true); }

    void visit(const Path* t_dc) override
    {
      std::size_t at = 0;
      for (const int n : t_dc->nper)
      {
        const std::size_t k =
            std::min<std::size_t>(n > 0 ? n : 0, t_dc->points.size() - at);
        poly(span<gvertex<double>>(t_dc->points.data() + at, k), true);
        at += k;
      }
    }
  } v(t_circle, t_poly);

  for_each_draw_call(t_path.outlines, [&](const DrawCall& t_dc) { t_dc.visit(&v); });
}

// Maps the outline of a glyph (size 1, y down) to device coordinates: scaled
// by the run's size, rotated about the glyph's origin and moved there.
class glyph_placement
{
 public:
  explicit glyph_placement(const GlyphRun& t_run)
      : m_c(std::cos(t_run.rot * 3.14159265358979323846 / 180))
      , m_s(std::sin(t_run.rot * 3.14159265358979323846 / 180))
      , m_size(t_run.size)
  {
  }

  // A point of the outline of the glyph at t_origin.
  gvertex<double> outline(gvertex<double> t_origin, gvertex<double> t_q) const
  {
    return rotated(t_origin, {t_q.x * m_size, t_q.y * m_size});
  }

  // t_q (bigpts, relative to t_origin) rotated about t_origin.
  gvertex<double> rotated(gvertex<double> t_origin, gvertex<double> t_q) const
  {
    return {t_origin.x + m_c * t_q.x + m_s * t_q.y,
            t_origin.y - m_s * t_q.x + m_c * t_q.y};
  }

 private:
  double m_c, m_s, m_size;
};

// Visits the outlines of the glyphs of t_run in device coordinates: per
// contour t_move(p), then t_line(p), t_quad(p0, c, p) and t_cubic(c1, c2, p)
// (p0 is the current point), and t_close(). Bitmap glyphs are left out.
template <typename Move, typename LineTo, typename Quad, typename Cubic, typename Close>
void for_each_glyph_contour(const GlyphRun& t_run, Move&& t_move, LineTo&& t_line,
                            Quad&& t_quad, Cubic&& t_cubic, Close&& t_close)
{
  const glyph_placement place(t_run);
  for (const auto& g : t_run.glyphs)
  {
    if (g.outline == nullptr)
    {
      continue;
    }
    const gvertex<double>* p = g.outline->points.data();
    gvertex<double> cur{0, 0};
    bool open = false;
    for (const uint8_t op : g.outline->ops)
    {
      switch (op)
      {
        case GlyphOutline::MOVE:
          if (open)
          {
            t_close();
          }
          cur = place.outline(g.pos, *p++);
          t_move(cur);
          open = true;
          break;
        case GlyphOutline::LINE:
          cur = place.outline(g.pos, *p++);
          t_line(cur);
          break;
        case GlyphOutline::QUAD:
        {
          const auto c = place.outline(g.pos, p[0]);
          const auto e = place.outline(g.pos, p[1]);
          p += 2;
          t_quad(cur, c, e);
          cur = e;
          break;
        }
        default:
        {
          const auto c1 = place.outline(g.pos, p[0]);
          const auto c2 = place.outline(g.pos, p[1]);
          const auto e = place.outline(g.pos, p[2]);
          p += 3;
          t_cubic(c1, c2, e);
          cur = e;
          break;
        }
      }
    }
    if (open)
    {
      t_close();
    }
  }
}

// Visits the bitmap glyphs of t_glyphs as rasters (rotated about their
// bottom left corner, as R rotates rasters), in the draw call's clip and
// mask.
template <typename F>
void for_each_glyph_image(const Glyphs& t_glyphs, F&& t_fun)
{
  const GlyphRun& run = *t_glyphs.run;
  const glyph_placement place(run);
  Raster r;
  r.clip_id = t_glyphs.clip_id;
  r.mask = t_glyphs.mask;
  r.rot = run.rot;
  r.interpolate = true;
  for (const auto& g : run.glyphs)
  {
    const GlyphOutline* o = g.outline;
    if (o == nullptr || o->raster.empty())
    {
      continue;
    }
    const auto bl = place.rotated(g.pos, {o->box.x, o->box.y + o->box.height});
    r.raster = {o->raster.data(), o->raster.size()};
    r.wh = o->wh;
    r.rect = {bl.x, bl.y - o->box.height, o->box.width, o->box.height};
    t_fun(static_cast<const Raster&>(r));
  }
}

}  // namespace renderers

}  // namespace unigd

#endif /* __UNIGD_DRAW_DATA_H__ */
