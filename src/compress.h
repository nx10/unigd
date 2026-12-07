#ifndef __UNIGD_COMPRESS_H__
#define __UNIGD_COMPRESS_H__

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// Deflate with libdeflate where unigd was built with it, else with zlib.
namespace unigd
{
namespace compr
{
// Writes zlib streams (RFC 1950). Keeps its compressor and buffers between
// calls, so use one for many inputs.
class ZlibEncoder
{
 public:
  ZlibEncoder();
  ~ZlibEncoder();
  ZlibEncoder(const ZlibEncoder&) = delete;
  ZlibEncoder& operator=(const ZlibEncoder&) = delete;

  // Appends a zlib stream of the input to t_out. Returns false on failure.
  bool append(const uint8_t* t_input, std::size_t t_size, std::vector<uint8_t>* t_out);

 private:
  struct State;
  std::unique_ptr<State> m_state;
};

// Gzip stream (RFC 1952) of the input, empty on failure.
std::vector<uint8_t> gzip(const uint8_t* t_input, std::size_t t_size);

}  // namespace compr
}  // namespace unigd

#endif /* __UNIGD_COMPRESS_H__ */
