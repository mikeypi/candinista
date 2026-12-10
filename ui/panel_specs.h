#ifndef PANEL_SPECS_H
#define PANEL_SPECS_H

#include "panel.h"
#include "units.h"
#include <gtk/gtk.h>
#include <stddef.h>

typedef struct {
  double arc_start_angle;
  double arc_end_angle;
  int illuminated;
} arc_segment;

typedef struct {
  Panel base;
  unit_type units;
  char label[80];
  char output_format[80];
  PanelValue sample;
  double min;
  double max;
  double radius;
  double start_angle;
  double end_angle;
  int segment_count;
  arc_segment *arc_segments;
  double segment_gap_size;
} RadialPanel;

typedef struct {
  double min;
  double max;
  double start_x;
  double start_y;
  double height;
  double width;
  int illuminated;
} bargraph_segment;

/* concrete type */
typedef struct {
  Panel base;
  unit_type units;
  char label[80];
  char output_format[80];
  PanelValue sample;
  double min;
  double max;
  double bargraph_origin_x;
  double bargraph_origin_y;
  double bargraph_width;
  double bargraph_height;
  int bargraph_segment_count;
  bargraph_segment *bargraph_segments;
} LinearPanel;

/* concrete type */
typedef struct {
  Panel base;
  unit_type units;
  char label[80];
  char output_format[80];
  PanelValue sample;
} TextPanel;

/* concrete type */
typedef struct {
  Panel base;
  unit_type units;
  gint64 next_update;
  char lines[3][80];
} InfoPanel;

/* concrete type */
typedef struct {
  Panel base;
  unit_type units;
  PanelValue samples[17];
  PanelRevision groups[5];
  char local_time[80];
  char utc_time[16];
  int time_color;
  bool time_available;
} GPSPanel;

/* concrete type */
typedef struct {
  double pressure;
  double temperature;
  double battery_voltage;
  double leak;
  bool leak_available;
  register_state state;
  int color;
  bool available;
} TPMSSample;

typedef struct {
  Panel base;
  unit_type pressure_units;
  unit_type temperature_units;
  TPMSSample samples[4];
  PanelRevision groups[4];
} TPMSPanel;

#endif
