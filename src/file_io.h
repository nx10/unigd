#ifndef __UNIGD_FILE_IO_H__
#define __UNIGD_FILE_IO_H__

#include <cstdio>
#include <string>

namespace unigd
{
// t_path is UTF-8 on Windows, native elsewhere.
std::FILE* open_file(const std::string& t_path, const char* t_mode);
void remove_file(const std::string& t_path);
}  // namespace unigd

#endif /* __UNIGD_FILE_IO_H__ */
