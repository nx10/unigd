#ifndef __UNIGD_COMPRESS_H__
#define __UNIGD_COMPRESS_H__

#include <cstddef>
#include <cstdint>
#include <vector>

// Deflate with libdeflate where unigd was built with it, else with zlib.
namespace unigd
{
namespace compr
{
// Appends a zlib stream (RFC 1950) of the input to t_out. Returns false on failure.
bool zlib(const uint8_t* t_input, std::size_t t_size, std::vector<uint8_t>* t_out);

// Gzip stream (RFC 1952) of the input, empty on failure.
std::vector<uint8_t> gzip(const uint8_t* t_input, std::size_t t_size);

}  // namespace compr
}  // namespace unigd

#endif /* __UNIGD_COMPRESS_H__ */
