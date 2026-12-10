#ifndef TPMS_RENDER_H
#define TPMS_RENDER_H
#include "panel_specs.h"
#include <cairo.h>
void draw_classic_tpms(cairo_t *, const TPMSPanel *, double, double);
void draw_vfd_tpms(cairo_t *, const TPMSPanel *, double, double);
void draw_analog_tpms(cairo_t *, const TPMSPanel *, double, double);
void draw_tpms_car(cairo_t *, double, double, const TPMSPanel *);
void draw_shared_tpms(cairo_t *, const TPMSPanel *, double, double);
#endif
