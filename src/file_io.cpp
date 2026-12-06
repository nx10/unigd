// No R headers: windows.h macros stay out of the R code.
#include "file_io.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef NOGDI
#define NOGDI
#endif
#include <windows.h>
#endif

namespace unigd
{
#ifdef _WIN32
namespace
{
// UTF-16 copy of a UTF-8 string, for the wide-character file API.
std::wstring utf8_to_wide(const std::string& t_str)
{
  const int size = static_cast<int>(t_str.size());
  const int n = MultiByteToWideChar(CP_UTF8, 0, t_str.data(), size, nullptr, 0);
  std::wstring out(n > 0 ? n : 0, wchar_t());
  if (n > 0)
  {
    MultiByteToWideChar(CP_UTF8, 0, t_str.data(), size, &out[0], n);
  }
  return out;
}
}  // namespace
#endif

std::FILE* open_file(const std::string& t_path, const char* t_mode)
{
#ifdef _WIN32
  const std::string mode(t_mode);
  return _wfopen(utf8_to_wide(t_path).c_str(),
                 std::wstring(mode.begin(), mode.end()).c_str());
#else
  return std::fopen(t_path.c_str(), t_mode);
#endif
}

void remove_file(const std::string& t_path)
{
#ifdef _WIN32
  _wremove(utf8_to_wide(t_path).c_str());
#else
  std::remove(t_path.c_str());
#endif
}
}  // namespace unigd
