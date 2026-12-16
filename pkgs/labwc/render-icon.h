// render-icon.h: Монохромные пиктограммы активного рендера
// Автор: Елчинян Арен Артурович, 2026, архитектура x86_64 и aarch64, ABI Cairo
// Подсистема: панель, первое и последнее изменение: 15.12.2026
// Доступ: общедоступный
#ifndef SYNAPSE_RENDER_ICON_H
#define SYNAPSE_RENDER_ICON_H

#include <cairo.h>
#include "render-status.h"

// Рисовать различимые силуэты даже в одноцветной теме
static inline void draw_render_icon(cairo_t *cr, double x, double y, enum render_mode mode) {
    cairo_save(cr);
    cairo_translate(cr, x, y);
    cairo_set_line_width(cr, 1.65);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

    switch (mode) {
    case RENDER_INTEL:
        cairo_arc(cr, 0, 0, 8, 0, 6.2831853);
        cairo_move_to(cr, 0, -0.5);
        cairo_line_to(cr, 0, 4);
        cairo_stroke(cr);
        cairo_arc(cr, 0, -4, 1.1, 0, 6.2831853);
        cairo_fill(cr);
        break;
    case RENDER_AMD:
        cairo_move_to(cr, -7, -7);
        cairo_line_to(cr, 7, -7);
        cairo_line_to(cr, 7, 7);
        cairo_line_to(cr, 3, 3);
        cairo_line_to(cr, 3, -3);
        cairo_line_to(cr, -3, -3);
        cairo_close_path(cr);
        cairo_move_to(cr, -7, -1);
        cairo_line_to(cr, -7, 7);
        cairo_line_to(cr, 1, 7);
        cairo_stroke(cr);
        break;
    case RENDER_NVIDIA:
        cairo_move_to(cr, -9, 0);
        cairo_curve_to(cr, -4, -7, 4, -7, 9, 0);
        cairo_curve_to(cr, 4, 7, -4, 7, -9, 0);
        cairo_stroke(cr);
        cairo_arc(cr, 1, 0, 3, 0, 6.2831853);
        cairo_stroke(cr);
        break;
    default:
        cairo_rectangle(cr, -6.5, -6.5, 13, 13);
        for (int i = -4; i <= 4; i += 4) {
            cairo_move_to(cr, i, -9);
            cairo_line_to(cr, i, -7);
            cairo_move_to(cr, i, 7);
            cairo_line_to(cr, i, 9);
        }
        cairo_stroke(cr);
        cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_font_size(cr, 9);
        cairo_move_to(cr, -3, 3);
        if (mode == RENDER_UNKNOWN) cairo_show_text(cr, "?");
        else if (mode == RENDER_UNAVAILABLE) cairo_show_text(cr, "×");
        else if (mode == RENDER_SOFTWARE) cairo_show_text(cr, "S");
        else cairo_show_text(cr, "G");
        break;
    }
    cairo_restore(cr);
}

#endif
