#include "linear-render.h"
#include <assert.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cairo-misc.h"
#include "panel.h"
#include "panel_specs.h"
#include "units.h"

static bool linear_update(Panel *p) {
  LinearPanel *rp = (LinearPanel *)p;
  return panel_update_value(p, rp->units, &rp->sample);
}

void draw_linear_gauge_panel(GtkDrawingArea *area, cairo_t *cr, int width,
                             int height, gpointer user_data) {
  (void)area;
  LinearPanel *rp = *(LinearPanel **)user_data;
  assert(NULL != rp);

  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;
  if (!rp->sample.available) {
    cairo_restore(cr);
    return;
  }
  switch (rp->base.theme) {
  case DISPLAY_ANALOG_1970S:
    draw_analog_linear(cr, rp, width, height);
    break;
  case DISPLAY_JAPANESE_VFD:
    draw_vfd_linear(cr, rp, width, height);
    break;
  default:
    draw_classic_linear(cr, rp, width, height);
    break;
  }
  cairo_restore(cr);
}

static bool linear_finalize(Panel *p) {
  LinearPanel *lg = (LinearPanel *)p;
  if ((0 == lg->max) && (0 == lg->min)) {
    fprintf(stderr, "error: max and min not specified for linear gauge\n");
  }

  if (lg->min > lg->max) {
    fprintf(stderr, "error: min greater than max for linear gauge\n");
  }

  lg->bargraph_origin_x = DEFAULT_BARGRAPH_ORIGIN_X;
  lg->bargraph_origin_y = DEFAULT_BARGRAPH_ORIGIN_Y;
  lg->bargraph_width = DEFAULT_BARGRAPH_WIDTH;
  lg->bargraph_height = DEFAULT_BARGRAPH_HEIGHT;
  lg->bargraph_segment_count = DEFAULT_BARGRPAH_SEGMENT_COUNT;

  lg->bargraph_segments = (bargraph_segment *)calloc(lg->bargraph_segment_count,
                                                     sizeof(bargraph_segment));

  if (!lg->bargraph_segments) return false;

  double delta_x = lg->bargraph_width / lg->bargraph_segment_count;
  double total_x = lg->bargraph_origin_x;
  double y;

  for (int i = 0; i < lg->bargraph_segment_count; i++) {
    lg->bargraph_segments[i].width = delta_x;
    lg->bargraph_segments[i].start_x = total_x;
    lg->bargraph_segments[i].start_y = lg->bargraph_origin_y;
    y = sqrt(pow(total_x / lg->bargraph_width, 2) + 1) - 1;
    lg->bargraph_segments[i].height = (y + 0.1) * lg->bargraph_height;
    lg->bargraph_segments[i].max =
        (lg->max - lg->min) * ((double)i / (double)lg->bargraph_segment_count) +
        lg->min;
    total_x += delta_x;
  }
  return true;
}

static void linear_destroy(Panel *p) {
  free(((LinearPanel *)p)->bargraph_segments);
}

static const struct PanelVTable linear_vtable = {
    .finalize = linear_finalize,
    .destroy = linear_destroy,
    .update = linear_update,
    .draw = draw_linear_gauge_panel,
};

Panel *create_linear_gauge_panel(void) {
  LinearPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &linear_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
