#define XOFFSET 0
#define YOFFSET 40

#define _GNU_SOURCE
#include <assert.h>
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cairo-misc.h"
#include "panel.h"
#include "panel_specs.h"
#include "registers.h"

#define ECUMASTERS_LATTITUDE_REGISTER 0
#define ECUMASTERS_LONGITUDE_REGISTER 1
#define ECUMASTERS_SPEED_REGISTER 2
#define ECUMASTERS_ALTITUDE_REGISTER 3
#define ECUMASTERS_SAT_COUNT_REGISTER 4
#define ECUMASTERS_GPS_STATUS_REGISTER 5
#define ECUMASTERS_HEADING_MOTION_REGISTER 6
#define ECUMASTERS_VEHICLE_MOTION_REGISTER 7
#define ECUMASTERS_X_ACCELERATION_REGISTER 8
#define ECUMASTERS_Y_ACCELERATION_REGISTER 9
#define ECUMASTERS_Z_ACCELERATION_REGISTER 10
#define ECUMASTERS_UTC_YEAR_REGISTER 11
#define ECUMASTERS_UTC_MONTH_REGISTER 12
#define ECUMASTERS_UTC_DAY_REGISTER 13
#define ECUMASTERS_UTC_HOUR_REGISTER 14
#define ECUMASTERS_UTC_MINUTE_REGISTER 15
#define ECUMASTERS_UTC_SECOND_REGISTER 16

static bool gps_update(Panel *p) {
  GPSPanel *rp = (GPSPanel *)p;
  const unsigned int starts[] = {0, 2, 6, 8, 11};
  const unsigned int counts[] = {2, 4, 2, 3, 6};
  bool changed = false;
  if (p->data_register_id_count < 17)
    return false;

  for (unsigned int i = 0; i < 5; i++) {
    double values[6];
    guint64 revision;
    register_state state = register_read_group_revision(p->data_register_ids + starts[i],
                                               counts[i], values, &revision);
    if (!panel_revision_changed(&rp->groups[i], revision, state))
      continue;
    changed = true;
    if (i == 4)
      rp->time_available = false;
    else
      for (unsigned int j = 0; j < counts[i]; j++)
        rp->samples[starts[i] + j].available = false;
    if (state == STALE)
      continue;
    if (i == 4) {
      struct tm gps = {0};
      gps.tm_year = values[0] - 1900;
      gps.tm_mon = values[1] - 1;
      gps.tm_mday = values[2];
      gps.tm_hour = values[3];
      gps.tm_min = values[4];
      gps.tm_sec = values[5];
      time_t t = timegm(&gps);
      struct tm *local = localtime(&t);
      rp->time_color = state == TIMEOUT ? p->timeout_warn_color : p->foreground_color;
      if (local)
        rp->time_available = strftime(rp->local_time, sizeof rp->local_time,
                                      "%d-%m-%Y  %H:%M:%S", local) != 0;
    } else {
      for (unsigned int j = 0; j < counts[i]; j++) {
        PanelValue *sample = &rp->samples[starts[i] + j];
        sample->state = state;
        sample->value = values[j];
        sample->color = state == TIMEOUT ? p->timeout_warn_color
                                         : get_fg_color(p, values[j]);
        sample->available = true;
      }
    }
  }
  return changed;
}

void draw_gps_panel(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                    gpointer user_data) {
  (void)area;

  GPSPanel *rp = *(GPSPanel **)user_data;
  assert(NULL != rp);


  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  if (rp->base.data_register_id_count < 17) {
    cairo_restore(cr);
    return;
  }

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
      set_digital_font(cr, value_size);
      cairo_text_extents(cr, values[i], &ext);
      if (ext.width > value_width)
        value_size *= value_width / ext.width;
    }
    set_label_font(cr, label_size);
    cairo_text_extents(cr, labels[i], &ext);
    if (ext.width > label_width)
      label_size *= label_width / ext.width;
  }

  for (unsigned int i = 0; i < 11; i++) {
    const int column = columns == 2 && i >= 6 ? 1 : 0;
    const int row = column ? i - 6 : i;
    const double x = column * column_width;
    const double y = top_margin + (row + 0.72) * row_height;
    if (values[i][0]) {
      if (indices[i] == ECUMASTERS_GPS_STATUS_REGISTER) {
        set_label_font(cr, label_size);
        cairo_text_extents(cr, values[i], &ext);
        if (ext.width > value_width) set_label_font(cr, label_size * value_width / ext.width);
        set_rgba(cr, rp->base.foreground_color, 1.0);
      } else {
        set_digital_font(cr, value_size);
        set_rgba(cr, rp->samples[indices[i]].color, 1.0);
      }
      draw_ink_aligned_text(cr, x + value_right, y, values[i], true);
    }
    set_label_font(cr, label_size);
    set_rgba(cr, rp->base.foreground_color, 1.0);
    draw_ink_aligned_text(cr, x + label_left, y, labels[i], false);
  }

  if (rp->time_available) {
    double time_size = row_height * 0.72;
    set_digital_font(cr, time_size);
    cairo_text_extents(cr, rp->local_time, &ext);
    if (ext.width > width * 0.9)
      set_digital_font(cr, time_size * width * 0.9 / ext.width);
    set_rgba(cr, rp->time_color, 1.0);
    draw_ink_aligned_text(cr, width * 0.95,
                          top_margin + (rows + 0.72) * row_height,
                          rp->local_time, true);
  }

  cairo_stroke(cr);
  cairo_restore(cr);
}

static const struct PanelVTable gps_vtable = {
    .draw = draw_gps_panel,
    .update = gps_update,
};

Panel *create_gps_panel(void) {
  GPSPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg -> base.vtable = &gps_vtable;
  lg -> units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg -> base;
}
