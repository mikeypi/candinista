#ifndef PANEL_SPECS_H
#define PANEL_SPECS_H

#include <stddef.h>
#include <gtk/gtk.h>
#include "units.h"
#include "panel.h"

typedef struct
{
    double arc_start_angle;
    double arc_end_angle;
    int illuminated;
} arc_segment;

typedef struct {
    Panel base;
    unit_type units;
    char label[80];
    char output_format[80];
    double min;
    double max;
    double radius;
    double start_angle;
    double end_angle;
    int segment_count;
    arc_segment* arc_segments;
    double segment_gap_size;
} RadialPanel;

typedef struct
{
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
    double min;
    double max;
    double bargraph_origin_x;
    double bargraph_origin_y;
    double bargraph_width;
    double bargraph_height;
    int bargraph_segment_count;
    bargraph_segment* bargraph_segments;
} LinearPanel;

/* concrete type */
typedef struct {
    Panel base;
    unit_type units;
    char label[80];
    char output_format[80];
} TextPanel;

/* concrete type */
typedef struct {
    Panel base;
    unit_type units;
} InfoPanel;

/* concrete type */
typedef struct {
    Panel base;
    unit_type units;
} GPSPanel;

/* concrete type */
typedef struct {
    Panel base;
    unit_type pressure_units;
    unit_type temperature_units;
} TPMSPanel;

#endif
