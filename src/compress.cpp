#include "compress.h"

#include <algorithm>
#include <zlib.h>

#ifndef UNIGD_NO_LIBDEFLATE
#include <libdeflate.h>
#endif

namespace unigd
{
namespace compr
{
namespace
{
// zlib's counters are 32-bit: input goes in steps of at most 1 GiB, and the
// output grows in small steps.
constexpr std::size_t in_step = std::size_t{1} << 30;
constexpr std::size_t out_step = std::size_t{256} << 10;

#ifndef UNIGD_NO_LIBDEFLATE
// Level 6, libtiff's default: TIFF files are as small as libtiff made them.
constexpr int libdeflate_level = 6;
// libdeflate needs an output buffer of the bound of the compressed size, about
// the input size. Larger input is gzipped with zlib, which streams.
constexpr std::size_t libdeflate_max_gzip = std::size_t{64} << 20;
#else
// About as fast as libdeflate for TIFF, with 20 to 45% larger files of plots;
// levels 4 to 6 take 1.5 to 1.8 times as long.
constexpr int zlib_level = 3;
#endif

struct ZStream
{
  z_stream zs{};
  bool live = false;

  ~ZStream()
  {
    if (live)
    {
      deflateEnd(&zs);
    }
  }
};

// Deflates the input with an initialized or reset stream, appending to t_out.
bool zlib_deflate(z_stream* t_zs, const uint8_t* t_input, std::size_t t_size,
                  std::vector<uint8_t>* t_out)
{
  t_zs->next_in = const_cast<Bytef*>(t_input);  // zlib does not write to it
  t_zs->avail_in = 0;
  int ret = Z_OK;
  while (ret == Z_OK)
  {
    if (t_zs->avail_in == 0)
    {
      const std::size_t n = std::min(t_size, in_step);
      t_zs->avail_in = static_cast<uInt>(n);
      t_size -= n;
    }
    const std::size_t used = t_out->size();
    t_out->resize(used + out_step);
    t_zs->next_out = t_out->data() + used;
    t_zs->avail_out = static_cast<uInt>(out_step);
    ret = deflate(t_zs, t_size == 0 ? Z_FINISH : Z_NO_FLUSH);
    t_out->resize(used + out_step - t_zs->avail_out);
  }
  return ret == Z_STREAM_END;
}

std::vector<uint8_t> zlib_gzip(const uint8_t* t_input, std::size_t t_size)
{
  ZStream s;
  if (deflateInit2(&s.zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8,
                   Z_DEFAULT_STRATEGY) != Z_OK)
  {
    return {};
  }
  s.live = true;
  std::vector<uint8_t> out;
  if (!zlib_deflate(&s.zs, t_input, t_size, &out))
  {
    return {};
  }
  out.shrink_to_fit();
  return out;
}

}  // namespace

struct ZlibEncoder::State
{
#ifndef UNIGD_NO_LIBDEFLATE
  libdeflate_compressor* compressor = nullptr;
  std::unique_ptr<uint8_t[]> buffer;  // not zero-filled
  std::size_t buffer_size = 0;

  ~State()
  {
    if (compressor)
    {
      libdeflate_free_compressor(compressor);
    }
  }
#else
  ZStream stream;
#endif
};

ZlibEncoder::ZlibEncoder() : m_state(std::make_unique<State>()) {}

ZlibEncoder::~ZlibEncoder() = default;

bool ZlibEncoder::append(const uint8_t* t_input, std::size_t t_size,
                         std::vector<uint8_t>* t_out)
{
  State& s = *m_state;
#ifndef UNIGD_NO_LIBDEFLATE
  if (!s.compressor)
  {
    s.compressor = libdeflate_alloc_compressor(libdeflate_level);
    if (!s.compressor)
    {
      return false;
    }
  }
  const std::size_t bound = libdeflate_zlib_compress_bound(s.compressor, t_size);
  if (bound > s.buffer_size)
  {
    s.buffer.reset(new uint8_t[bound]);
    s.buffer_size = bound;
  }
  const std::size_t n =
      libdeflate_zlib_compress(s.compressor, t_input, t_size, s.buffer.get(), bound);
  t_out->insert(t_out->end(), s.buffer.get(), s.buffer.get() + n);
  return n > 0;
#else
  if (!s.stream.live)
  {
    if (deflateInit2(&s.stream.zs, zlib_level, Z_DEFLATED, 15, 8, Z_DEFAULT_STRATEGY) !=
        Z_OK)
    {
      return false;
    }
    s.stream.live = true;
  }
  else if (deflateReset(&s.stream.zs) != Z_OK)
  {
    return false;
  }
  return zlib_deflate(&s.stream.zs, t_input, t_size, t_out);
#endif
}

std::vector<uint8_t> gzip(const uint8_t* t_input, std::size_t t_size)
{
  try
  {
#ifndef UNIGD_NO_LIBDEFLATE
    if (t_size <= libdeflate_max_gzip)
    {
      const std::unique_ptr<libdeflate_compressor, decltype(&libdeflate_free_compressor)>
          c(libdeflate_alloc_compressor(libdeflate_level), &libdeflate_free_compressor);
      if (!c)
      {
        return zlib_gzip(t_input, t_size);
      }
      const std::size_t bound = libdeflate_gzip_compress_bound(c.get(), t_size);
      const std::unique_ptr<uint8_t[]> buffer(new uint8_t[bound]);  // not zero-filled
      const std::size_t n =
          libdeflate_gzip_compress(c.get(), t_input, t_size, buffer.get(), bound);
      return std::vector<uint8_t>(buffer.get(), buffer.get() + n);
    }
#endif
    return zlib_gzip(t_input, t_size);
  }
  catch (...)  // std::bad_alloc, std::length_error
  {
    return {};
  }
}

}  // namespace compr
}  // namespace unigd
