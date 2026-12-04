#include "yaml-output.h"
#define XOFFSET 0
#define YOFFSET 40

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
  if (!rp->sample.available)
    return;

  double value = rp->sample.value;
  int foreground_color = rp->sample.color;

  draw_panel_background(cr, &rp->base, width, height);
  draw_panel_border(cr, &rp->base, width, height);

  cairo_set_line_width(cr, 2.0);
  set_rgba(cr, foreground_color, 1.0);

  for (i = 0; i < rp->bargraph_segment_count; i++) {
    if (value > rp->bargraph_segments[i].max) {

      set_rgba(cr, foreground_color, 1.0);
      cairo_rectangle(cr, rp->bargraph_segments[i].start_x + 2,
                      rp->bargraph_segments[i].start_y + 2,
                      rp->bargraph_segments[i].width - 4,
                      rp->bargraph_segments[i].height - 4);
      cairo_fill(cr);
    }

    cairo_rectangle(
        cr, rp->bargraph_segments[i].start_x, rp->bargraph_segments[i].start_y,
        rp->bargraph_segments[i].width, rp->bargraph_segments[i].height);
    cairo_stroke(cr);
  }

  /*
   * Draw labels and current value
   */
  draw_units(cr, 238 + XOFFSET + 40, 85 + YOFFSET, rp->units,
             foreground_color);
  draw_label(cr, 70 + XOFFSET, 210 + YOFFSET, rp->label, foreground_color);

  draw_formatted_value(cr, (int)(width / 2.0), 160 + YOFFSET, value,
                       rp->output_format, DEFAULT_VALUE_FONT_SIZE,
                       VALUE_STANDARD, foreground_color, true, true);
}

void print_linear_panel(FILE *fp, const Panel *g) {
  const LinearPanel *rp = (const LinearPanel *)g;

  yaml_print_string(fp, "    label", rp->label);
  fprintf(fp, "    min_value: %.17g\n", rp->min);
  fprintf(fp, "    max_value: %.17g\n", rp->max);
  yaml_print_string(fp, "    output_format", rp->output_format);
  fprintf(fp, "    units: \"%s\"\n", str_from_unit_enum(rp->units));
}

static bool linear_set_parameter(Panel *p, const char *key, const char *value) {
  LinearPanel *lg = (LinearPanel *)p;
  if (strcmp(key, "label") == 0) {
    snprintf(lg->label, sizeof lg->label, "%s", value);
    return true;
  }
  if (strcmp(key, "output_format") == 0) {
    snprintf(lg->output_format, sizeof lg->output_format, "%s", value);
    return true;
  }
  if (strcmp(key, "min_value") == 0) {
    lg->min = atof(value);
    return true;
  }
  if (strcmp(key, "max_value") == 0) {
    lg->max = atof(value);
    return true;
  }
  if (strcmp(key, "units") == 0) {
    lg->units = enum_from_unit_str(value);
    return true;
  }
  return false;
}

static void linear_finalize(Panel *p) {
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
}

static const struct PanelVTable linear_vtable = {
    .set_parameter = linear_set_parameter,
    .finalize = linear_finalize,
    .update = linear_update,
    .draw = draw_linear_gauge_panel,
    .print = (void (*)(FILE *, const Panel *))print_linear_panel,
};

Panel *create_linear_gauge_panel(void) {
  LinearPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &linear_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
