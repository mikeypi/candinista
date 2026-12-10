#ifndef GPS_RENDER_H
#define GPS_RENDER_H
#include "panel_specs.h"
#include <cairo.h>
#include <stdbool.h>
void draw_classic_gps(cairo_t *, const GPSPanel *, int, int);
void draw_vfd_gps(cairo_t *, const GPSPanel *, int, int);
void draw_analog_gps(cairo_t *, const GPSPanel *, int, int);
void draw_shared_gps(cairo_t *, const GPSPanel *, int, int, bool analog);
void draw_driving_gps(cairo_t *, const GPSPanel *, int, int);
#endif
