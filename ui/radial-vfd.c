#include "radial-render.h"
#include "cairo-misc.h"
#include "theme-style.h"
#include "units.h"
#include <math.h>
#include <stdio.h>

void draw_vfd_radial(cairo_t *cr, const RadialPanel *rp) {
  const double center = RADIAL_LOGICAL_SIZE / 2.0;
  double value = rp->sample.value;
  int foreground_color = rp->sample.color;
  foreground_color = vfd_color(&rp->base, foreground_color, rp->sample.state);
  double t = rp->max > rp->min ? CLAMP((value - rp->min) / (rp->max - rp->min), 0.0, 1.0) : 0.0;
  if (!isfinite(t)) t = 0;
  /* Reserve the outer ring for scale labels, independent of the classic arc. */
  const double start = 3.0 * M_PI / 4.0;
  const double sweep = 3.0 * M_PI / 2.0;
  const double radius = 108.0;
  cairo_translate(cr, 0, 6);
  const double step = sweep / rp->segment_count;
  for (int i = 0; i < rp->segment_count; ++i) {
    cairo_save(cr);
    cairo_translate(cr, center, center);
    cairo_rotate(cr, start + (i + 0.5) * step);
    const double length = (i + 1) % 5 == 0 ? 29.0 : 24.0;
    draw_vfd_segment(cr, radius + 12 - length, -5.5, length, 11,
                     foreground_color, t >= (i + 1.0) / rp->segment_count,
                     rp->base.glow);
    cairo_restore(cr);
  }

  cairo_save(cr);
  set_rgba(cr, foreground_color, 0.75);
  set_label_font(cr, 14.4);
  if (isfinite(rp->min) && isfinite(rp->max) && rp->max > rp->min) {
    double ticks[8];
    int count = vfd_ticks(rp->min, rp->max, ticks);
    /* Always show both endpoints; suppress nearby interior labels. */
    double previous = 0.0;
    for (int i = -1; i <= count; ++i) {
      double v = i < 0 ? rp->min : i == count ? rp->max : ticks[i];
      double f = (v - rp->min) / (rp->max - rp->min);
      if (i >= 0 && i < count && (f - previous < 0.12 || f > 0.88))
        continue;
      previous = f;
      double a = start + f * sweep;
      double x = cos(a), y = sin(a);
      cairo_move_to(cr, center + 122*x, center + 122*y);
      cairo_line_to(cr, center + 126*x, center + 126*y);
      cairo_set_line_width(cr, 1.3);
      cairo_stroke(cr);
      char text[32];
      snprintf(text, sizeof text, "%.4g", convert_units(v, rp->units));
      cairo_text_extents_t ext;
      cairo_text_extents(cr, text, &ext);
      double tx = CLAMP(center + (133 + ext.width/2*fabs(x) + ext.height/2*fabs(y))*x, 5 + ext.width/2, 295 - ext.width/2);
      double ty = CLAMP(center + (133 + ext.width/2*fabs(x) + ext.height/2*fabs(y))*y, 5 + ext.height/2 - 6, 295 - ext.height/2 - 6);
      cairo_move_to(cr, tx - ext.x_bearing - ext.width/2,
                    ty - ext.y_bearing - ext.height/2);
      cairo_show_text(cr, text);
    }
  }
  char *label = g_utf8_strup(rp->label, -1);
  set_label_font(cr, 18);
  cairo_text_extents_t ext;
  cairo_text_extents(cr, label, &ext);
  if (ext.width > 140) set_label_font(cr, 18 * 140 / ext.width);
  draw_text(cr, center, 113, label, TEXT_CENTER);
  g_free(label);
  set_label_font(cr, 17);
  draw_text(cr, center, 215, str_from_unit_enum(rp->units), TEXT_CENTER);
  cairo_restore(cr);
  draw_formatted_value(cr, center, 181, convert_units(value, rp->units), rp->output_format,
                       DEFAULT_VALUE_FONT_SIZE - 10, VALUE_COMPACT,
                       foreground_color, true, false);
}
