#include "radial-render.h"
#include "theme.h"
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

static bool radial_update(Panel *p) {
  RadialPanel *rp = (RadialPanel *)p;
  return panel_update_value(p, &rp->sample);
}

void draw_radial_gauge_panel(GtkDrawingArea *area, cairo_t *cr, int width,
                             int height, gpointer user_data) {
  (void)area;
  RadialPanel *rp = *(RadialPanel **)user_data;
  assert(NULL != rp);


  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  if (!rp->sample.available) {
    draw_unavailable_sample(cr, &rp->base, rp->label, width, height, rp->sample.state);
    cairo_restore(cr);
    return;
  }
  if (!begin_panel_content(cr, width, height, RADIAL_LOGICAL_SIZE, RADIAL_LOGICAL_SIZE,
                           rp->sample.available))
    return;

  theme_get(rp->base.theme)->draw_radial(cr, rp);
  cairo_restore(cr);
  draw_palette_warning(cr, &rp->base, rp->sample.color_role, width, height);
}

static bool radial_finalize(Panel *p) {
  RadialPanel *lg = (RadialPanel *)p;
  if ((0 == lg->max) && (0 == lg->min)) {
    fprintf(stderr, "error: max and min not specified for radial gauge\n");
  }

  if (lg->min > lg->max) {
    fprintf(stderr, "error: min greater than max for radial gauge\n");
  }

  lg->radius = DEFAULT_RADIUS;
  lg->start_angle = DEFAULT_START_ANGLE;
  lg->end_angle = DEFAULT_END_ANGLE;
  lg->segment_count = DEFAULT_SEGMENT_COUNT;
  lg->segment_gap_size = DEFAULT_SEGMENT_GAP_SIZE;

  lg->arc_segments =
      (arc_segment *)malloc(lg->segment_count * sizeof(arc_segment));

  if (!lg->arc_segments) return false;

  for (int i = 0; i < lg->segment_count; i++) {
    double size_subarc_angle =
        (lg->end_angle - lg->start_angle) / lg->segment_count;
    lg->arc_segments[i].arc_start_angle =
        lg->start_angle + i * size_subarc_angle;
    lg->arc_segments[i].arc_end_angle = lg->arc_segments[i].arc_start_angle +
                                        size_subarc_angle -
                                        lg->segment_gap_size;
  }
  return true;
}

static void radial_destroy(Panel *p) {
  free(((RadialPanel *)p)->arc_segments);
}

static const struct PanelVTable radial_vtable = {
    .finalize = radial_finalize,
    .destroy = radial_destroy,
    .update = radial_update,
    .draw = draw_radial_gauge_panel,
};

Panel *create_radial_gauge_panel(void) {
  RadialPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &radial_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
