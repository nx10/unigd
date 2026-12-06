#include "uuid.h"

#include <cstdint>
#include <random>

#include <fmt/format.h>

namespace unigd
{
namespace uuid
{
std::string uuid()
{
  // Renderers run on several threads at once (svgp from server threads).
  // Seeded with 64 bits, so ids differ across sessions too.
  thread_local std::mt19937_64 gen(
      []
      {
        std::random_device rd;
        return (std::uint64_t{rd()} << 32) ^ rd();
      }());
  // 48 bits: unlikely to collide even with many inlined plots in one document.
  std::uniform_int_distribution<std::uint64_t> dist(0, (std::uint64_t{1} << 48) - 1);
  return fmt::format("{:012x}", dist(gen));
}
}  // namespace uuid

}  // namespace unigd
