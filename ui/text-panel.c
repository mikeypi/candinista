#include <assert.h>
#include <math.h>
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cairo-misc.h"
#include "panel.h"
#include "panel_specs.h"
#include "units.h"

static bool text_update(Panel *p) {
  TextPanel *rp = (TextPanel *)p;
  return panel_update_value(p, &rp->sample);
}

void draw_text_panel(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                     gpointer user_data) {
  (void)area;
  TextPanel *rp = *(TextPanel **)user_data;
  assert(NULL != rp);


  double value = rp->sample.value;
  unsigned int foreground_color = panel_theme_rgb(&rp->base, rp->sample.color_role);

  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  if (!rp->sample.available) {
    draw_unavailable_sample(cr, &rp->base, rp->label, width, height, rp->sample.state);
    cairo_restore(cr);
    return;
  }

  const double margin = 0.06 * fmin(width, height);
  const double usable_width = width - 2 * margin;
  const double usable_height = height - 2 * margin;
  const char *units = str_from_unit_enum(rp->units);
  char buffer[80];
  snprintf(buffer, sizeof buffer, rp->output_format, convert_units(value, rp->units));

  /* Measure both header fields at a common reference size. */
  cairo_text_extents_t label_ext, units_ext, value_ext;
  set_label_font(cr, 30.0);
  cairo_text_extents(cr, rp->label, &label_ext);
  cairo_text_extents(cr, units, &units_ext);
  double header_scale = fmin(usable_height * 0.20 / 30.0,
      (usable_width - margin) /
      fmax(1.0, label_ext.width + units_ext.width));
  set_label_font(cr, 30.0 * header_scale);
  cairo_text_extents(cr, rp->label, &label_ext);
  cairo_text_extents(cr, units, &units_ext);
  double header_height = fmax(label_ext.height, units_ext.height);
  set_rgba(cr, foreground_color, 1.0);
  draw_ink_aligned_text(cr, margin, margin - label_ext.y_bearing,
                        rp->label, false);
  draw_ink_aligned_text(cr, width - margin, margin - units_ext.y_bearing,
                        units, true);

  /* Fit the actual numerical ink into the remaining rectangle. */
  double top = margin + header_height + margin;
  double bottom = height - margin;
  if (bottom > top && buffer[0] != '\0') {
    set_digital_font(cr, 85.0);
    cairo_text_extents(cr, buffer, &value_ext);
    double scale = fmin(usable_width / fmax(1.0, value_ext.width),
                        (bottom - top) / fmax(1.0, value_ext.height));
    set_digital_font(cr, 85.0 * scale);
    cairo_text_extents(cr, buffer, &value_ext);
    cairo_move_to(cr, (width - value_ext.width) / 2.0 - value_ext.x_bearing,
                  (top + bottom - value_ext.height) / 2.0 - value_ext.y_bearing);
    cairo_show_text(cr, buffer);
  }
  cairo_restore(cr);
  draw_palette_warning(cr, &rp->base, rp->sample.color_role, width, height);
}

static const struct PanelVTable text_vtable = {
    .update = text_update,
    .draw = draw_text_panel,
};

Panel *create_text_panel(void) {
  TextPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &text_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
