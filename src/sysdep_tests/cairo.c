#include <cairo.h>
#include <cairo-pdf.h>
#include <cairo-ps.h>

/* Reference every cairo entry point unigd uses, so a static libcairo pulls
   in the same archive members (and fails here if they need X11). */
typedef void (*fn_t)(void);
const fn_t unigd_cairo_used[] = {
    (fn_t)cairo_arc,
    (fn_t)cairo_clip,
    (fn_t)cairo_close_path,
    (fn_t)cairo_create,
    (fn_t)cairo_curve_to,
    (fn_t)cairo_destroy,
    (fn_t)cairo_fill,
    (fn_t)cairo_fill_preserve,
    (fn_t)cairo_font_face_destroy,
    (fn_t)cairo_font_face_status,
    (fn_t)cairo_font_options_create,
    (fn_t)cairo_font_options_destroy,
    (fn_t)cairo_format_stride_for_width,
    (fn_t)cairo_get_antialias,
    (fn_t)cairo_get_group_target,
    (fn_t)cairo_get_matrix,
    (fn_t)cairo_get_source,
    (fn_t)cairo_image_surface_create,
    (fn_t)cairo_image_surface_create_for_data,
    (fn_t)cairo_line_to,
    (fn_t)cairo_matrix_init_scale,
    (fn_t)cairo_matrix_rotate,
    (fn_t)cairo_move_to,
    (fn_t)cairo_new_path,
    (fn_t)cairo_paint,
    (fn_t)cairo_pattern_set_extend,
    (fn_t)cairo_pattern_set_filter,
    (fn_t)cairo_pdf_surface_create_for_stream,
    (fn_t)cairo_ps_surface_create_for_stream,
    (fn_t)cairo_ps_surface_set_eps,
    (fn_t)cairo_rectangle,
    (fn_t)cairo_rel_move_to,
    (fn_t)cairo_reset_clip,
    (fn_t)cairo_restore,
    (fn_t)cairo_rotate,
    (fn_t)cairo_save,
    (fn_t)cairo_scale,
    (fn_t)cairo_scaled_font_create,
    (fn_t)cairo_scaled_font_destroy,
    (fn_t)cairo_scaled_font_status,
    (fn_t)cairo_select_font_face,
    (fn_t)cairo_set_antialias,
    (fn_t)cairo_set_dash,
    (fn_t)cairo_set_font_size,
    (fn_t)cairo_set_line_cap,
    (fn_t)cairo_set_line_join,
    (fn_t)cairo_set_line_width,
    (fn_t)cairo_set_miter_limit,
    (fn_t)cairo_set_scaled_font,
    (fn_t)cairo_set_source_rgb,
    (fn_t)cairo_set_source_rgba,
    (fn_t)cairo_set_source_surface,
    (fn_t)cairo_show_glyphs,
    (fn_t)cairo_show_text,
    (fn_t)cairo_stroke,
    (fn_t)cairo_surface_destroy,
    (fn_t)cairo_surface_get_font_options,
    (fn_t)cairo_surface_get_type,
    (fn_t)cairo_surface_write_to_png_stream,
    (fn_t)cairo_text_extents,
    (fn_t)cairo_translate,
};

int main(int argc, char **argv)
{
  (void)argv;
  return unigd_cairo_used[argc % (sizeof(unigd_cairo_used) / sizeof(fn_t))] == 0;
}
