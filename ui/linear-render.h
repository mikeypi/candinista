#ifndef LINEAR_RENDER_H
#define LINEAR_RENDER_H

#include "panel_specs.h"
#include <cairo.h>
#include <stdbool.h>

/* Renderers own coordinate scaling; caller owns Cairo save/restore. */
void draw_classic_linear(cairo_t *cr, const LinearPanel *p, int width, int height);
void draw_vfd_linear(cairo_t *cr, const LinearPanel *p, int width, int height);
void draw_analog_linear(cairo_t *cr, const LinearPanel *p, int width, int height);
/* Shared classic/VFD bargraph geometry. */
void draw_segmented_linear(cairo_t *cr, const LinearPanel *p, int width, int height, bool vfd);

#endif
