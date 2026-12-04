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

  if (rp->base.data_register_id_count < 17)
    return;

  const unsigned int starts[] = {0, 2, 6, 8, 11};
  const unsigned int counts[] = {2, 4, 2, 3, 6};
  register_state states[5];
  double values[17];
  for (unsigned int i = 0; i < 5; i++) {
    states[i] = register_read_group(rp->base.data_register_ids + starts[i],
                                    counts[i], values + starts[i]);
  }

  const unsigned int left[] = {0, 1, 2, 6, 7, 3};
  const unsigned int left_groups[] = {0, 0, 1, 2, 2, 1};
  for (unsigned int i = 0; i < 6; i++) {
    register_state state = states[left_groups[i]];
    if (state != STALE) {
      double d = values[left[i]];
      set_rgba(cr, state == TIMEOUT ? rp->base.timeout_warn_color
                                   : get_fg_color(&rp->base, d), 1.0);
      snprintf(abuf, sizeof abuf, "%.1f", d);
      draw_numeric_field(cr, (int)xx, (int)yy, abuf, 5);
    }
    yy += delta_y;
  }

  if (states[4] != STALE) {
    struct tm gps = {0};
    gps.tm_year = values[11] - 1900;
    gps.tm_mon = values[12] - 1;
    gps.tm_mday = values[13];
    gps.tm_hour = values[14];
    gps.tm_min = values[15];
    gps.tm_sec = values[16];
    time_t t = timegm(&gps);
    struct tm *local = localtime(&t);
    if (local) {
      set_rgba(cr, states[4] == TIMEOUT ? rp->base.timeout_warn_color
                                       : rp->base.foreground_color, 1.0);
      strftime(abuf, sizeof abuf, "%d-%m-%Y  %H:%M:%S", local);
      draw_text(cr, (int)(xx + 260), (int)(yy + 20), abuf, TEXT_RIGHT);
    }
  }

  xx = 210;
  yy = 43;
  const unsigned int right[] = {8, 9, 10, 4, 5};
  const unsigned int right_groups[] = {3, 3, 3, 1, 1};
  for (unsigned int i = 0; i < 5; i++) {
    register_state state = states[right_groups[i]];
    if (state != STALE) {
      double d = values[right[i]];
      set_rgba(cr, state == TIMEOUT ? rp->base.timeout_warn_color
                                   : get_fg_color(&rp->base, d), 1.0);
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
