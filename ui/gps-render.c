#include "gps-render.h"
#include "cairo-misc.h"
#include <stdio.h>
#include <string.h>

#define ECUMASTERS_SAT_COUNT_REGISTER 4
#define ECUMASTERS_GPS_STATUS_REGISTER 5

/* DSEG gives hyphens a digit-sized advance. Tighten the ink gaps
 * on either side of a hyphen, without changing other glyph spacing.
 * Use the same layout for measurement and right-aligned drawing. */
static double gps_digital_text(cairo_t *cr, bool analog, const char *text,
                               double right, double y, bool draw) {
  if (analog || !strchr(text, '-')) {
    cairo_text_extents_t ext;
    cairo_text_extents(cr, text, &ext);
    if (draw) draw_ink_aligned_text(cr, right, y, text, true);
    return ext.width;
  }
  double origins[strlen(text)];
  double pen = 0.0, left = 0.0, end = 0.0, previous_end = 0.0;
  cairo_matrix_t matrix;
  cairo_get_font_matrix(cr, &matrix);
  const double hyphen_gap = matrix.xx * 0.055;
  size_t n = strlen(text);
  for (size_t i = 0; i < n; i++) {
    char glyph[] = {text[i], '\0'};
    cairo_text_extents_t ext;
    cairo_text_extents(cr, glyph, &ext);
    if (i && (text[i] == '-' || text[i - 1] == '-') &&
        text[i] != ' ' && text[i - 1] != ' ')
      pen = previous_end + hyphen_gap - ext.x_bearing;
    origins[i] = pen;
    if (ext.width > 0.0) {
      double ink_left = pen + ext.x_bearing;
      previous_end = ink_left + ext.width;
      if (i == 0 || ink_left < left) left = ink_left;
      if (previous_end > end) end = previous_end;
    }
    pen += ext.x_advance;
  }
  if (draw) {
    for (size_t i = 0; i < n; i++) {
      char glyph[] = {text[i], '\0'};
      cairo_move_to(cr, right - end + origins[i], y);
      cairo_show_text(cr, glyph);
    }
  }
  return end - left;
}

void draw_shared_gps(cairo_t *cr, const GPSPanel *rp, int width, int height, bool analog) {

  static const unsigned int indices[] = {0, 1, 2, 6, 7, 3, 8, 9, 10, 4, 5};
  static const char *const labels[] = {"lat", "long", "speed", "h-motion",
      "v-motion", "alt", "x-accel", "y-accel", "z-accel", "sat count", "Status"};
  /* Use one column in narrow panels and two in wider panels. */
  const int columns = width >= height * 0.85 ? 2 : 1;
  const int rows = columns == 2 ? 6 : 11;
  const double column_width = (double)width / columns;
  const double top_margin = height * 0.035;
  const double row_height = (height - top_margin) / (rows + 1);
  const double margin = column_width * 0.035;
  const double value_right = column_width * 0.50;
  const double label_left = column_width * 0.53;
  const double value_width = value_right - margin;
  const double label_width = column_width - margin - label_left;
  double value_size = row_height * 0.82;
  double label_size = row_height * 0.65;
  cairo_text_extents_t ext;
  char values[11][80];

  /* Measure actual readings and labels before drawing, keeping a common
   * font size across rows and preventing long readings from overlapping. */
  for (unsigned int i = 0; i < 11; i++) {
    const PanelValue *sample = &rp->samples[indices[i]];
    values[i][0] = '\0';
    if (indices[i] == ECUMASTERS_GPS_STATUS_REGISTER) {
      const char *status = !sample->available || sample->state != VALID ? "No Data" :
          sample->value == 1 ? "No Fix" : sample->value == 3 ? "GPS-2D" :
          sample->value == 4 ? "GPS-3D" : "Unknown";
      snprintf(values[i], sizeof values[i], "%s", status);
    } else if (sample->available) {
      snprintf(values[i], sizeof values[i],
               indices[i] == ECUMASTERS_SAT_COUNT_REGISTER ? "%.0f" : "%.1f",
               indices[i] == ECUMASTERS_SAT_COUNT_REGISTER ?
                   (double)(int)sample->value : sample->value);
      theme_font(cr, &rp->base, value_size, true);
      double ink_width = gps_digital_text(cr, analog, values[i], 0, 0, false);
      if (ink_width > value_width)
        value_size *= value_width / ink_width;
    }
    theme_font(cr, &rp->base, label_size, false);
    cairo_text_extents(cr, labels[i], &ext);
    if (ext.width > label_width)
      label_size *= label_width / ext.width;
  }

  for (unsigned int i = 0; i < 11; i++) {
    const int column = columns == 2 && i >= 6 ? 1 : 0;
    const int row = column ? i - 6 : i;
    const double x = column * (column_width - margin);
    const double y = top_margin + (row + 0.72) * row_height;
    if (values[i][0]) {
      if (indices[i] == ECUMASTERS_GPS_STATUS_REGISTER) {
        theme_font(cr, &rp->base, label_size, false);
        cairo_text_extents(cr, values[i], &ext);
        if (ext.width > value_width) theme_font(cr, &rp->base, label_size * value_width / ext.width, false);
        set_rgba(cr, vfd_color(&rp->base, rp->base.foreground_color, VALID), 1.0);
      } else {
        theme_font(cr, &rp->base, value_size, true);
        set_rgba(cr, vfd_color(&rp->base, rp->samples[indices[i]].color, rp->samples[indices[i]].state), 1.0);
      }
      if (indices[i] == ECUMASTERS_GPS_STATUS_REGISTER)
        draw_ink_aligned_text(cr, x + value_right, y, values[i], true);
      else
        gps_digital_text(cr, analog, values[i], x + value_right, y, true);
    }
    theme_font(cr, &rp->base, label_size, false);
    set_rgba(cr, vfd_color(&rp->base, rp->base.foreground_color, VALID), 1.0);
    draw_ink_aligned_text(cr, x + label_left, y, labels[i], false);
  }

  if (rp->time_available) {
    double time_size = row_height * 0.72;
    theme_font(cr, &rp->base, time_size, true);
    double ink_width = gps_digital_text(cr, analog, rp->local_time, 0, 0, false);
    if (ink_width > width * 0.9)
      theme_font(cr, &rp->base, time_size * width * 0.9 / ink_width, true);
    set_rgba(cr, vfd_color(&rp->base, rp->time_color, rp->groups[4].state), 1.0);
    gps_digital_text(cr, analog, rp->local_time, width * 0.95,
                     top_margin + (rows + 0.72) * row_height, true);
  }

  cairo_stroke(cr);
}
