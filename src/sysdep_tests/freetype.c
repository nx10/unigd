#include <ft2build.h>
#include FT_FREETYPE_H
#include <cairo-ft.h>

#if !CAIRO_HAS_FT_FONT
#error "cairo has no FreeType font backend"
#endif

/* The FreeType and cairo-ft entry points unigd uses (Cairo's glyph runs).
   cairo-ft.h can need fontconfig's headers. */
int main(int argc, char **argv)
{
  FT_Library library;
  FT_Face face;
  if (FT_Init_FreeType(&library) != 0)
  {
    return 1;
  }
  if (argc > 1 && FT_New_Memory_Face(library, (const FT_Byte *)argv[1], 1, 0, &face) == 0)
  {
    cairo_font_face_destroy(cairo_ft_font_face_create_for_ft_face(face, 0));
    FT_Done_Face(face);
  }
  return 0;
}
