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

  int i;

  double value = rp->sample.value;
  int foreground_color = rp->sample.color;

  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  if (!rp->sample.available) {
    cairo_restore(cr);
    return;
  }

  /* Keep fonts and strokes uniform, but let the bargraph use the width. */
  double scale = fmin(width / 340.0, height / 300.0);
  double logical_width = width / scale;
  double logical_height = height / scale;
  double bar_scale = (logical_width - 40.0) / rp->bargraph_width;
  double extra_y = logical_height - 300.0;
  cairo_scale(cr, scale, scale);

  cairo_set_line_width(cr, 2.0);
  set_rgba(cr, foreground_color, 1.0);

  for (i = 0; i < rp->bargraph_segment_count; i++) {
    const bargraph_segment *segment = &rp->bargraph_segments[i];
    double x = 20.0 + (segment->start_x - rp->bargraph_origin_x) * bar_scale;
    double y = segment->start_y + extra_y * 0.10;
    double w = segment->width * bar_scale;
    double h = segment->height;

    if (value > segment->max && w > 4.0 && h > 4.0) {
      cairo_rectangle(cr, x + 2, y + 2, w - 4, h - 4);
      cairo_fill(cr);
    }
    cairo_rectangle(cr, x, y, w, h);
    cairo_stroke(cr);
  }

  draw_units(cr, logical_width - 62.0, 125.0 + extra_y * 0.35,
             rp->units, foreground_color);

  /* Center the label independently of the available panel width. */
  cairo_save(cr);
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE);
  cairo_text_extents_t ext;
  cairo_text_extents(cr, rp->label, &ext);
  if (ext.width > logical_width - 40.0)
    set_label_font(cr, DEFAULT_LABEL_FONT_SIZE * (logical_width - 40.0) / ext.width);
  cairo_text_extents(cr, rp->label, &ext);
  draw_ink_aligned_text(cr, (logical_width - ext.width) / 2.0,
                        250.0 + extra_y * 0.85, rp->label, false);
  cairo_restore(cr);

  draw_formatted_value(cr, logical_width / 2.0, 200.0 + extra_y * 0.60,
                       value, rp->output_format, DEFAULT_VALUE_FONT_SIZE,
                       VALUE_STANDARD, foreground_color, true, true);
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
