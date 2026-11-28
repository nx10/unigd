#include <zlib.h>

int main(void)
{
  z_stream s;
  s.zalloc = Z_NULL;
  s.zfree = Z_NULL;
  s.opaque = Z_NULL;
  if (deflateInit2(&s, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 15 + 16, 8,
                   Z_DEFAULT_STRATEGY) != Z_OK)
    return 1;
  deflateEnd(&s);
  return 0;
}
