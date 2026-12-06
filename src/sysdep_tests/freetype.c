#include <ft2build.h>
#include FT_FREETYPE_H

/* The FreeType entry points unigd uses (Cairo's glyph runs, cairo-ft). */
int main(int argc, char **argv)
{
  FT_Library library;
  FT_Face face;
  if (FT_Init_FreeType(&library) != 0)
  {
    return 1;
  }
  if (argc > 1 && FT_New_Face(library, argv[1], 0, &face) == 0)
  {
    FT_Done_Face(face);
  }
  return 0;
}
