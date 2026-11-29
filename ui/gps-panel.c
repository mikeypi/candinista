#define XOFFSET 0
#define YOFFSET 40

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <gtk/gtk.h>
#include <math.h>
#include <assert.h>

#include "units.h"
#include "registers.h"
#include "sensor.h"
#include "panel.h"
#include "cairo-misc.h"
#include "gtk-glue.h"
#include "candinista.h"
#include "panel_specs.h"
 
void draw_gps_panel (GtkDrawingArea* area,
		      cairo_t* cr,
		      int width,
		      int height,
		      gpointer user_data)
{
  (void) area;
  
  GPSPanel* rp = *(GPSPanel**) user_data;  
  assert (NULL != rp);

  int background_color = rp -> base.background_color;
  
  double xx;
  double yy;
  char abuf[80];
  
  set_rgba (cr, background_color, 1.0);
  cairo_paint (cr);

  if (0 != rp -> base.border) {
    cairo_set_line_width (cr, 1.0);
    set_rgba (cr, rp -> base.foreground_color, 1.0);
    rounded_rectangle (cr, 5.0, 5.0, height - 10, width - 10, 5.0);
    cairo_stroke (cr);
  }

  cairo_select_font_face (cr, "DSEG7Classic", CAIRO_FONT_SLANT_ITALIC, CAIRO_FONT_WEIGHT_NORMAL);

  cairo_set_font_size (cr, DEFAULT_VALUE_FONT_SIZE - 45);
  cairo_set_line_width (cr, 1.0);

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

  double d;
  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_LATTITUDE_REGISTER], &d)) {
      return;
  }
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 5);
  yy += delta_y;
  
  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_LONGITUDE_REGISTER], &d)) {
      return;
  }
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 5);
  yy += delta_y;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_SPEED_REGISTER], &d)) {
      return;
  }
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 5);
  yy += delta_y;
  
  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_HEADING_MOTION_REGISTER], &d)) {
      return;
  }
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 5);
  yy += delta_y;
  
  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_VEHICLE_MOTION_REGISTER], &d)) {
      return;
  }
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 5);
  yy += delta_y;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_ALTITUDE_REGISTER], &d)) {
      return;
  }
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 5);
  yy += delta_y;

  struct tm gps;
  
  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_UTC_YEAR_REGISTER], &d)) {
      return;
  }
  gps.tm_year = d - 1900;
  
  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_UTC_MONTH_REGISTER], &d)) {
      return;
  }
  gps.tm_mon = d - 1;
  
  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_UTC_DAY_REGISTER], &d)) {
      return;
  }  
  gps.tm_mday = d;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_UTC_HOUR_REGISTER], &d)) {
      return;
  }  
  gps.tm_hour = d;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_UTC_MINUTE_REGISTER], &d)) {
      return;
  }
  gps.tm_min = d;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_UTC_SECOND_REGISTER], &d)) {
      return;
  }  
  gps.tm_sec = d;

time_t t = timegm (&gps);
struct tm *local = localtime (&t);

sprintf (abuf, "%02d-%02d-%04d  %02d:%02d:%02d",
         local -> tm_mday,
         local -> tm_mon + 1,           /* back to 1-based for display */
         local -> tm_year + 1900,       /* full 4-digit year */
         local -> tm_hour,
         local -> tm_min,
         local -> tm_sec);

  show_text_left_justified (cr, xx + 260, yy + 20, abuf);
  yy += delta_y;

  xx = 210;
  yy = 43;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_X_ACCELERATION_REGISTER], &d)) {
      return;
  }  
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 4);
  yy += delta_y;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_Y_ACCELERATION_REGISTER], &d)) {
      return;
  }  
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 4);
  yy += delta_y;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_Z_ACCELERATION_REGISTER], &d)) {
      return;
  }  
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 4);
  yy += delta_y;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_SAT_COUNT_REGISTER], &d)) {
      return;
  }  
  sprintf (abuf, "%d", (int)d);
  show_text_right_justified (cr, xx, yy, abuf, 4);
  yy += delta_y;

  if (!register_read(rp -> base.data_register_ids[ECUMASTERS_GPS_STATUS_REGISTER], &d)) {
      return;
  }  
  sprintf (abuf, "%.1f", d);
  show_text_right_justified (cr, xx, yy, abuf, 4);
  yy += delta_y;

  cairo_select_font_face (cr, "Orbitron", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE - 14);

  char *labels[] = {
    "lat",
    "long",
    "speed",
    "h-motion",
    "v-motion",
    "alt",
    "x-accel",
    "y-accel",
    "z-accel",
    "sat count",
    "gps"};

  xx = 100;
  yy = 43;

  show_text_unjustified (cr, xx, yy, labels[0]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[1]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[2]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[3]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[4]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[5]);
  yy += delta_y;

  xx = 250;
  yy = 43;
  
  show_text_unjustified (cr, xx, yy, labels[6]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[7]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[8]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[9]);
  yy += delta_y;
  show_text_unjustified (cr, xx, yy, labels[10]);
  yy += delta_y;
    
  cairo_stroke (cr);
}

void print_gps_panel (FILE* fp, const Panel* g)
{
  (void) fp;
  (void) g;
}

static const struct PanelVTable gps_vtable = {
  .draw = draw_gps_panel,
  .print = (void (*) (FILE* fp, const Panel*)) print_gps_panel,
};

Panel* create_gps_panel (Panel* p) {
  GPSPanel *lg = g_new0 (typeof (*lg), 1);
  
  panel_init_base (p, (Panel*) lg);
  lg -> base.vtable = &gps_vtable;

  return (Panel*) lg;
}
