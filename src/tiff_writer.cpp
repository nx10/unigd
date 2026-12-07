#include "tiff_writer.h"

#include <algorithm>
#include <cstddef>
#include <zlib.h>

// Baseline TIFF 6.0 with one IFD. The image is split into strips of about
// 1 MiB, each compressed to a zlib stream (Compression = 8, no predictor).
// The tags, their types and values are those libtiff wrote for unigd before.

namespace unigd
{
namespace
{
constexpr std::size_t strip_bytes = 1 << 20;
// Levels 4 to 6 make 15 to 30% smaller files of plots, but renders take 1.5 to
// 1.8 times as long.
constexpr int level = 3;
constexpr uint32_t samples = 4;

constexpr uint32_t SHORT = 3;
constexpr uint32_t LONG = 4;

// Little-endian.
void put(std::vector<uint8_t>* t_out, uint32_t t_value, int t_bytes)
{
  for (int i = 0; i < t_bytes; ++i)
  {
    t_out->push_back(static_cast<uint8_t>(t_value >> (8 * i)));
  }
}

bool encode(const uint8_t* t_pixels, uint32_t t_width, uint32_t t_height,
            std::vector<uint8_t>* t_out)
{
  const std::size_t row_bytes = std::size_t{t_width} * samples;
  const auto rows_per_strip = static_cast<uint32_t>(
      std::clamp<std::size_t>(strip_bytes / row_bytes, 1, t_height));
  const uint32_t n_strips = (t_height - 1) / rows_per_strip + 1;
  std::vector<uint32_t> offsets(n_strips);
  std::vector<uint32_t> counts(n_strips);

  // Header (the IFD offset is filled in below), then the strips.
  t_out->assign({'I', 'I', 42, 0, 0, 0, 0, 0});
  for (uint32_t s = 0; s < n_strips; ++s)
  {
    const uint32_t rows = std::min(rows_per_strip, t_height - s * rows_per_strip);
    const auto len = static_cast<uLong>(row_bytes * rows);
    auto size = compressBound(len);
    const std::size_t at = t_out->size();
    t_out->resize(at + size);
    if (compress2(t_out->data() + at, &size, t_pixels + row_bytes * rows_per_strip * s,
                  len, level) != Z_OK)
    {
      return false;
    }
    t_out->resize(at + size);
    if (uint64_t{t_out->size()} > UINT32_MAX)
    {
      return false;  // classic TIFF has 32-bit offsets
    }
    offsets[s] = static_cast<uint32_t>(at);
    counts[s] = static_cast<uint32_t>(size);
  }
  if (t_out->size() % 2 != 0)
  {
    t_out->push_back(0);  // the IFD starts on a word boundary
  }

  // The IFD, then the values that do not fit in an entry's 4 bytes.
  const uint32_t n_entries = 12;
  const uint64_t ifd = t_out->size();
  const uint64_t bits_at = ifd + 2 + 12 * n_entries + 4;
  const uint64_t offsets_at = bits_at + 2 * samples;
  const uint64_t counts_at = offsets_at + 4 * n_strips;
  const uint64_t end = counts_at + 4 * n_strips;
  if (end > UINT32_MAX)
  {
    return false;
  }
  t_out->reserve(static_cast<std::size_t>(end));
  const bool single = n_strips == 1;
  const uint32_t entries[n_entries][4] = {
      // tag, type, count, value
      {256, SHORT, 1, t_width},                               // ImageWidth
      {257, SHORT, 1, t_height},                              // ImageLength
      {258, SHORT, samples, static_cast<uint32_t>(bits_at)},  // BitsPerSample
      {259, SHORT, 1, 8},                                     // Compression: deflate
      {262, SHORT, 1, 2},  // PhotometricInterpretation: RGB
      {273, LONG, n_strips, single ? offsets[0] : static_cast<uint32_t>(offsets_at)},
      {274, SHORT, 1, 1},               // Orientation: top left
      {277, SHORT, 1, samples},         // SamplesPerPixel
      {278, SHORT, 1, rows_per_strip},  // RowsPerStrip
      {279, LONG, n_strips, single ? counts[0] : static_cast<uint32_t>(counts_at)},
      {284, SHORT, 1, 1},  // PlanarConfiguration: contiguous
      {338, SHORT, 1, 1},  // ExtraSamples: premultiplied alpha
  };
  for (std::size_t i = 0; i < 4; ++i)
  {
    (*t_out)[4 + i] = static_cast<uint8_t>(ifd >> (8 * i));
  }
  put(t_out, n_entries, 2);
  for (const auto& e : entries)
  {
    put(t_out, e[0], 2);
    put(t_out, e[1], 2);
    put(t_out, e[2], 4);
    put(t_out, e[3], 4);  // a single SHORT goes in the first 2 bytes
  }
  put(t_out, 0, 4);  // no next IFD
  for (uint32_t i = 0; i < samples; ++i)
  {
    put(t_out, 8, 2);
  }
  if (!single)
  {
    for (const uint32_t v : offsets)
    {
      put(t_out, v, 4);
    }
    for (const uint32_t v : counts)
    {
      put(t_out, v, 4);
    }
  }
  return true;
}

}  // namespace

bool tiff_write_rgba(const uint8_t* t_pixels, uint32_t t_width, uint32_t t_height,
                     std::vector<uint8_t>* t_out)
{
  bool ok = false;
  if (t_width > 0 && t_height > 0 && t_width <= UINT16_MAX && t_height <= UINT16_MAX)
  {
    try
    {
      ok = encode(t_pixels, t_width, t_height, t_out);
    }
    catch (...)  // std::bad_alloc, std::length_error
    {
      ok = false;
    }
  }
  if (!ok)
  {
    t_out->clear();
  }
  return ok;
}

}  // namespace unigd
