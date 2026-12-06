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
  thread_local std::mt19937 gen(std::random_device{}());
  return fmt::format("{:08x}", std::uniform_int_distribution<std::uint32_t>()(gen));
}
}  // namespace uuid

}  // namespace unigd
