#ifndef RADIAL_RENDER_H
#define RADIAL_RENDER_H

#include "panel_specs.h"
#include <cairo.h>

#define RADIAL_LOGICAL_SIZE 300.0

/* Renderers draw in logical coordinates; caller owns Cairo save/restore. */
void draw_analog_radial(cairo_t *cr, const RadialPanel *rp);
void draw_vfd_radial(cairo_t *cr, const RadialPanel *rp);
void draw_classic_radial(cairo_t *cr, const RadialPanel *rp);

#endif
