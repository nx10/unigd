#include "compress.h"

#include <algorithm>
#include <memory>

#ifndef UNIGD_NO_LIBDEFLATE
#include <libdeflate.h>
#else
#include <zlib.h>
#endif

namespace unigd
{
namespace compr
{
namespace
{
enum class Format
{
  zlib,
  gzip
};

#ifndef UNIGD_NO_LIBDEFLATE

// Level 6, libtiff's default: TIFF files are as small as libtiff made them.
constexpr int level = 6;

bool encode(const uint8_t* t_input, std::size_t t_size, Format t_format,
            std::vector<uint8_t>* t_out)
{
  const std::unique_ptr<libdeflate_compressor, decltype(&libdeflate_free_compressor)> c(
      libdeflate_alloc_compressor(level), &libdeflate_free_compressor);
  if (!c)
  {
    return false;
  }
  const bool gz = t_format == Format::gzip;
  const std::size_t at = t_out->size();
  t_out->resize(at + (gz ? libdeflate_gzip_compress_bound(c.get(), t_size)
                         : libdeflate_zlib_compress_bound(c.get(), t_size)));
  const std::size_t n =
      gz ? libdeflate_gzip_compress(c.get(), t_input, t_size, t_out->data() + at,
                                    t_out->size() - at)
         : libdeflate_zlib_compress(c.get(), t_input, t_size, t_out->data() + at,
                                    t_out->size() - at);
  t_out->resize(at + n);
  return n > 0;
}

#else

// TIFF at level 3 is about as fast as with libdeflate, with 20 to 45% larger
// files of plots; levels 4 to 6 take 1.5 to 1.8 times as long.
int level(Format t_format)
{
  return t_format == Format::zlib ? 3 : Z_DEFAULT_COMPRESSION;
}

struct Stream
{
  z_stream s{};

  ~Stream() { deflateEnd(&s); }
};

bool encode(const uint8_t* t_input, std::size_t t_size, Format t_format,
            std::vector<uint8_t>* t_out)
{
  Stream zs;
  if (deflateInit2(&zs.s, level(t_format), Z_DEFLATED,
                   t_format == Format::gzip ? 15 + 16 : 15, 8,
                   Z_DEFAULT_STRATEGY) != Z_OK)
  {
    return false;
  }
  // avail_in and avail_out are 32-bit: feed and grow in steps.
  constexpr std::size_t step = std::size_t{1} << 30;
  const std::size_t out_step = std::min(step, t_size / 2 + 64);
  zs.s.next_in = const_cast<Bytef*>(t_input);  // zlib does not write to it
  std::size_t left = t_size;
  int ret = Z_OK;
  while (ret == Z_OK)
  {
    if (zs.s.avail_in == 0)
    {
      const std::size_t n = std::min(left, step);
      zs.s.avail_in = static_cast<uInt>(n);
      left -= n;
    }
    const std::size_t used = t_out->size();
    t_out->resize(used + out_step);
    zs.s.next_out = t_out->data() + used;
    zs.s.avail_out = static_cast<uInt>(out_step);
    ret = deflate(&zs.s, left == 0 ? Z_FINISH : Z_NO_FLUSH);
    t_out->resize(used + out_step - zs.s.avail_out);
  }
  return ret == Z_STREAM_END;
}

#endif

}  // namespace

bool zlib(const uint8_t* t_input, std::size_t t_size, std::vector<uint8_t>* t_out)
{
  return encode(t_input, t_size, Format::zlib, t_out);
}

std::vector<uint8_t> gzip(const uint8_t* t_input, std::size_t t_size)
{
  std::vector<uint8_t> out;
  try
  {
    if (!encode(t_input, t_size, Format::gzip, &out))
    {
      out.clear();
    }
  }
  catch (...)  // std::bad_alloc, std::length_error
  {
    out.clear();
  }
  return out;
}

}  // namespace compr
}  // namespace unigd
