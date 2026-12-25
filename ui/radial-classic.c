#include "radial-render.h"
#include "cairo-misc.h"
#include "theme-style.h"
#include "units.h"
#include <math.h>
#include <stdio.h>

#define XOFFSET 0
#define YOFFSET 10

void draw_classic_radial(cairo_t *cr, const RadialPanel *rp) {
  const double center = RADIAL_LOGICAL_SIZE / 2.0;
  double value = rp->sample.value;
  unsigned int foreground_color = panel_theme_rgb(&rp->base, rp->sample.color_role);
  set_rgba(cr, foreground_color, 1.0);

  /* gauge arc */
  cairo_set_line_width(cr, 3.0);
  cairo_arc(cr, center, center, rp->radius + 10, rp->start_angle,
            rp->end_angle);
  cairo_stroke(cr);

  /* illuminated segments */
  cairo_set_line_width(cr, 7.0);

  double t = CLAMP((value - rp->min) / (rp->max - rp->min), 0.0, 1.0);
  double angle = rp->start_angle + t * (rp->end_angle - rp->start_angle);

  for (int i = 0; i < rp->segment_count; i++) {
    if (angle < rp->arc_segments[i].arc_end_angle) {
      set_rgba(cr, panel_theme_rgb(&rp->base, COLOR_INACTIVE),
               1.0);
    } else {
      set_rgba(cr, foreground_color, 1.0);
    }

    cairo_arc(cr, center, center, rp->radius + 2,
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

    double x1 = center + (rp->radius + ID) * cos(range_end);
    double y1 = center + (rp->radius + ID) * sin(range_end);

    set_rgba(cr, foreground_color, 1.0);

    cairo_new_sub_path(cr);

    cairo_arc(cr, center, center, rp->radius + ID, range_start,
              range_end);

    cairo_line_to(cr, x1, y1);

    cairo_arc_negative(cr, center, center, rp->radius + OD,
                       range_end, range_start);

    cairo_close_path(cr);
    cairo_fill(cr);
  }

  /*
   * Draw labels and current value
   */
  draw_units(cr, 238 + XOFFSET, 85 + YOFFSET, rp->units, foreground_color);
  draw_scale_value(cr, 255 + XOFFSET, 248 + YOFFSET, convert_units(rp->max, rp->units), 3,
                   foreground_color);
  draw_scale_value(cr, 60 + XOFFSET, 165 + YOFFSET, convert_units(rp->min, rp->units), 2,
                   foreground_color);
  draw_label(cr, 70 + XOFFSET, 210 + YOFFSET, rp->label, foreground_color);

  cairo_set_line_width(cr, 1.0);

  draw_formatted_value(cr, center, 160 + YOFFSET, convert_units(value, rp->units),
                       rp->output_format, DEFAULT_VALUE_FONT_SIZE - 10,
                       VALUE_COMPACT, foreground_color, true, true);
}
