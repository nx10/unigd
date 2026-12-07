#ifndef __UNIGD_TIFF_WRITER_H__
#define __UNIGD_TIFF_WRITER_H__

#include <cstdint>
#include <vector>

namespace unigd
{
// Encodes 8-bit RGBA pixels with premultiplied alpha (rows of 4 * width bytes,
// top to bottom) as a little-endian TIFF with deflate-compressed strips.
// Returns false, with t_out empty, if the image is too large or memory runs out.
bool tiff_write_rgba(const uint8_t* t_pixels, uint32_t t_width, uint32_t t_height,
                     std::vector<uint8_t>* t_out);

}  // namespace unigd

#endif /* __UNIGD_TIFF_WRITER_H__ */
