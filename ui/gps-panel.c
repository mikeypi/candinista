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


  double xx;
  double yy;
  char abuf[80];

  draw_panel_background(cr, &rp -> base, width, height);
  draw_panel_border(cr, &rp -> base, width, height);

  set_digital_font(cr, DEFAULT_VALUE_FONT_SIZE - 45);
  cairo_set_line_width(cr, 1.0);

  const double delta_y = 36;

  xx = 50;
  yy = 43;

  if (rp->base.data_register_id_count < 17)
    return;

  const unsigned int left[] = {0, 1, 2, 6, 7, 3};
  for (unsigned int i = 0; i < 6; i++) {
    const PanelValue *sample = &rp->samples[left[i]];
    if (sample->available) {
      set_rgba(cr, sample->color, 1.0);
      snprintf(abuf, sizeof abuf, "%.1f", sample->value);
      draw_numeric_field(cr, (int)xx, (int)yy, abuf, 5);
    }
    yy += delta_y;
  }

  if (rp->time_available) {
    set_rgba(cr, rp->time_color, 1.0);
    draw_text(cr, (int)(xx + 260), (int)(yy + 20), rp->local_time, TEXT_RIGHT);
  }

  xx = 210;
  yy = 43;
  const unsigned int right[] = {8, 9, 10, 4, 5};
  for (unsigned int i = 0; i < 5; i++) {
    const PanelValue *sample = &rp->samples[right[i]];
    if (sample->available) {
      double d = sample->value;
      set_rgba(cr, sample->color, 1.0);
      if (right[i] == ECUMASTERS_SAT_COUNT_REGISTER)
        snprintf(abuf, sizeof abuf, "%d", (int)d);
      else
        snprintf(abuf, sizeof abuf, "%.1f", d);
      draw_numeric_field(cr, (int)xx, (int)yy, abuf, 4);
    }
    yy += delta_y;
  }

  set_rgba(cr, rp->base.foreground_color, 1.0);
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE - 14);

  char *labels[] = {"lat",      "long",      "speed",   "h-motion",
                    "v-motion", "alt",       "x-accel", "y-accel",
                    "z-accel",  "sat count", "gps"};

  xx = 100;
  yy = 43;

  draw_text(cr, (int)(xx), (int)(yy), labels[0], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[1], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[2], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[3], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[4], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[5], TEXT_LEFT);
  yy += delta_y;

  xx = 250;
  yy = 43;

  draw_text(cr, (int)(xx), (int)(yy), labels[6], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[7], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[8], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[9], TEXT_LEFT);
  yy += delta_y;
  draw_text(cr, (int)(xx), (int)(yy), labels[10], TEXT_LEFT);
  yy += delta_y;

  cairo_stroke(cr);
}

void print_gps_panel(FILE *fp, const Panel *g) {
  const GPSPanel *p = (const GPSPanel *)g;
  fprintf(fp, "    units: \"%s\"\n", str_from_unit_enum(p -> units));
}

static bool gps_set_parameter(Panel *p, const char *key, const char *value) {
  GPSPanel *lg = (GPSPanel *)p;
  if (strcmp(key, "units") == 0) {
    lg -> units = enum_from_unit_str(value);
    return true;
  }
  return false;
}

static const struct PanelVTable gps_vtable = {
    .set_parameter = gps_set_parameter,
    .draw = draw_gps_panel,
    .update = gps_update,
    .print = (void (*)(FILE *fp, const Panel *))print_gps_panel,
};

Panel *create_gps_panel(void) {
  GPSPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg -> base.vtable = &gps_vtable;
  lg -> units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg -> base;
}
