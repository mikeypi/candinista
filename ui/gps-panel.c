#include <math.h>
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
#include "gps-render.h"
#include "theme.h"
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
    register_state state = register_read_group_partial(p->data_register_ids + starts[i],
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
    bool finite = true;
    for (unsigned int j = 0; j < counts[i]; j++)
      if (!isfinite(values[j])) finite = false;
    if (i == 4 && !finite) continue;
    if (i == 4) {
      struct tm gps = {0};
      gps.tm_year = values[0] - 1900;
      gps.tm_mon = values[1] - 1;
      gps.tm_mday = values[2];
      gps.tm_hour = values[3];
      gps.tm_min = values[4];
      gps.tm_sec = values[5];
      snprintf(rp->utc_time, sizeof rp->utc_time, "%02d:%02d",
               gps.tm_hour, gps.tm_min);
      time_t t = timegm(&gps);
      struct tm *local = localtime(&t);
      rp->time_color = state == TIMEOUT ? p->timeout_warn_color : p->foreground_color;
      if (local)
        rp->time_available = strftime(rp->local_time, sizeof rp->local_time,
                                      "%d-%m-%Y  %H:%M:%S", local) != 0;
    } else {
      for (unsigned int j = 0; j < counts[i]; j++) {
        PanelValue *sample = &rp->samples[starts[i] + j];
        sample->state = state == TIMEOUT ? TIMEOUT : isfinite(values[j]) ? VALID : INVALID;
        sample->value = values[j];
        sample->color = state == TIMEOUT ? p->timeout_warn_color
                                         : get_fg_color(p, values[j]);
        sample->available = isfinite(values[j]);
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

  const ThemeVTable *theme = theme_get(rp->base.theme);
  if (rp->base.type == GPS_DRIVING_PANEL)
    theme->draw_gps_driving(cr, rp, width, height);
  else
    theme->draw_gps(cr, rp, width, height);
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
