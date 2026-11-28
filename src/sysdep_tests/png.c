#include <png.h>

int main(void)
{
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  png_infop info = png_create_info_struct(png);
  png_destroy_write_struct(&png, &info);
  return 0;
}
