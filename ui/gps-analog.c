#include "gps-render.h"
#include "cairo-misc.h"

void draw_analog_gps(cairo_t *cr, const GPSPanel *rp, int width, int height) {
  analog_face(cr, &rp->base, width, height);
  draw_shared_gps(cr, rp, width, height, true);
}
