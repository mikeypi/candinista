#include "yaml-output.h"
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

#define XOFFSET 0
#define YOFFSET 10

static bool radial_update(Panel *p) {
  RadialPanel *rp = (RadialPanel *)p;
  return panel_update_value(p, rp->units, &rp->sample);
}

void draw_radial_gauge_panel(GtkDrawingArea *area, cairo_t *cr, int width,
                             int height, gpointer user_data) {
  (void)area;
  RadialPanel *rp = *(RadialPanel **)user_data;
  assert(NULL != rp);


  if (!rp->sample.available)
    return;

  double value = rp->sample.value;
  int foreground_color = rp->sample.color;

  draw_panel_background(cr, &rp->base, width, height);
  draw_panel_border(cr, &rp->base, width, height);

  set_rgba(cr, foreground_color, 1.0);

  /* gauge arc */
  cairo_set_line_width(cr, 3.0);
  cairo_arc(cr, width / 2.0, height / 2.0, rp->radius + 10, rp->start_angle,
            rp->end_angle);
  cairo_stroke(cr);

  /* illuminated segments */
  cairo_set_line_width(cr, 7.0);

  double t = CLAMP((value - rp->min) / (rp->max - rp->min), 0.0, 1.0);
  double angle = rp->start_angle + t * (rp->end_angle - rp->start_angle);

  for (int i = 0; i < rp->segment_count; i++) {
    if (angle < rp->arc_segments[i].arc_end_angle) {
      set_rgba(cr, foreground_color, 0.14);
    } else {
      set_rgba(cr, foreground_color, 1.0);
    }

    cairo_arc(cr, width / 2.0, height / 2.0, rp->radius + 2,
              rp->arc_segments[i].arc_start_angle,
              rp->arc_segments[i].arc_end_angle);

    cairo_stroke(cr);
  }

#define ID 11
#define OD 18

  if ((!isnan(rp->base.low_warn)) && (!isnan(rp->base.high_warn)) &&
      (!isnan(rp->min)) && (!isnan(rp->max))) {

    t = CLAMP((rp->base.low_warn - rp->min) / (rp->max - rp->min), 0.0, 1.0);
    double range_start =
        rp->start_angle + t * (rp->end_angle - rp->start_angle);

    t = CLAMP((rp->base.high_warn - rp->min) / (rp->max - rp->min), 0.0, 1.0);
    double range_end = rp->start_angle + t * (rp->end_angle - rp->start_angle);

    double x1 = (double)width / 2 + (rp->radius + ID) * cos(range_end);
    double y1 = (double)height / 2 + (rp->radius + ID) * sin(range_end);

    set_rgba(cr, foreground_color, 1.0);

    cairo_new_sub_path(cr);

    cairo_arc(cr, width / 2.0, height / 2.0, rp->radius + ID, range_start,
              range_end);

    cairo_line_to(cr, x1, y1);

    cairo_arc_negative(cr, width / 2.0, height / 2.0, rp->radius + OD,
                       range_end, range_start);

    cairo_close_path(cr);
    cairo_fill(cr);
  }

  /*
   * Draw labels and current value
   */
  draw_units(cr, 238 + XOFFSET, 85 + YOFFSET, rp->units, foreground_color);
  draw_scale_value(cr, 255 + XOFFSET, 248 + YOFFSET, rp->max, 3,
                   foreground_color);
  draw_scale_value(cr, 60 + XOFFSET, 165 + YOFFSET, rp->min, 2,
                   foreground_color);
  draw_label(cr, 70 + XOFFSET, 210 + YOFFSET, rp->label, foreground_color);

  cairo_set_line_width(cr, 1.0);

  draw_formatted_value(cr, (int)(width / 2.0), 160 + YOFFSET, value,
                       rp->output_format, DEFAULT_VALUE_FONT_SIZE - 10,
                       VALUE_COMPACT, foreground_color, true, true);
}

static void print_radial_gauge_panel(FILE *fp, const Panel *g) {
  const RadialPanel *rp = (const RadialPanel *)g;

  yaml_print_string(fp, "    label", rp->label);
  fprintf(fp, "    min_value: %.17g\n", rp->min);
  fprintf(fp, "    max_value: %.17g\n", rp->max);
  yaml_print_string(fp, "    output_format", rp->output_format);
  fprintf(fp, "    units: \"%s\"\n", str_from_unit_enum(rp->units));
}

static bool radial_set_parameter(Panel *p, const char *key, const char *value) {
  RadialPanel *lg = (RadialPanel *)p;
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

static void radial_finalize(Panel *p) {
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

  for (int i = 0; i < lg->segment_count; i++) {
    double size_subarc_angle =
        (lg->end_angle - lg->start_angle) / lg->segment_count;
    lg->arc_segments[i].arc_start_angle =
        lg->start_angle + i * size_subarc_angle;
    lg->arc_segments[i].arc_end_angle = lg->arc_segments[i].arc_start_angle +
                                        size_subarc_angle -
                                        lg->segment_gap_size;
  }
}

static const struct PanelVTable radial_vtable = {
    .set_parameter = radial_set_parameter,
    .finalize = radial_finalize,
    .update = radial_update,
    .draw = draw_radial_gauge_panel,
    .print = (void (*)(FILE *, const struct Panel *))print_radial_gauge_panel,
};

Panel *create_radial_gauge_panel(void) {
  RadialPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &radial_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
