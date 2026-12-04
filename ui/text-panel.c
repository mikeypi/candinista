#define XOFFSET 0
#define YOFFSET 40

#include <assert.h>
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
  return panel_update_value(p, rp->units, &rp->sample);
}

void draw_text_panel(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                     gpointer user_data) {
  (void)area;
  TextPanel *rp = *(TextPanel **)user_data;
  assert(NULL != rp);

  if (!rp->sample.available)
    return;

  double value = rp->sample.value;
  int foreground_color = rp->sample.color;

  draw_panel_background(cr, &rp->base, width, height);
  draw_panel_border(cr, &rp->base, width, height);

  /*
   * Draw labels and current value
   */
  draw_units(cr, 238 + XOFFSET + 40, 65 + YOFFSET, rp->units,
             foreground_color);
  draw_label(cr, 20 + XOFFSET, 10 + YOFFSET, rp->label, foreground_color);

  draw_formatted_value(cr, (int)(width / 2.0 - 20), 180 + YOFFSET, value,
                       rp->output_format, DEFAULT_VALUE_FONT_SIZE + 20,
                       VALUE_STANDARD, foreground_color, false, false);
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
