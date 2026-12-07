#include <libdeflate.h>

int main(void)
{
  unsigned char in[16] = {0};
  unsigned char out[64];
  struct libdeflate_compressor* c = libdeflate_alloc_compressor(6);
  if (!c)
    return 1;
  size_t n = libdeflate_zlib_compress(c, in, sizeof(in), out, sizeof(out)) +
             libdeflate_gzip_compress(c, in, sizeof(in), out, sizeof(out));
  libdeflate_free_compressor(c);
  return n == 0;
}
