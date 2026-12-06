#include "compress.h"

#include <vector>
#include <zlib.h>

namespace unigd
{
namespace compr
{
std::vector<uint8_t> compress(const uint8_t* input, size_t input_size)
{
  z_stream zs;
  zs.zalloc = Z_NULL;
  zs.zfree = Z_NULL;
  zs.opaque = Z_NULL;
  zs.avail_in = static_cast<uInt>(input_size);
  zs.next_in = (Bytef*)input;

  int ret = deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 | 16, 8,
                         Z_DEFAULT_STRATEGY);
  if (ret != Z_OK)
  {
    return {};
  }

  std::vector<uint8_t> buffer;

  for (;;)
  {
    const int chunk_size = 16384;
    const size_t old_size = buffer.size();
    buffer.resize(buffer.size() + chunk_size);

    zs.avail_out = chunk_size;
    zs.next_out = reinterpret_cast<Bytef*>(&buffer[old_size]);
    ret = deflate(&zs, Z_FINISH);
    if (ret == Z_STREAM_ERROR)
    {
      deflateEnd(&zs);
      return {};
    }
    buffer.resize(old_size + (chunk_size - zs.avail_out));

    if (zs.avail_out != 0)
    {
      break;
    }
  }
  deflateEnd(&zs);
  return buffer;
}

}  // namespace compr

}  // namespace unigd
