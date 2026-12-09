#include "gps-render.h"
#include "cairo-misc.h"

void draw_classic_gps(cairo_t *cr, const GPSPanel *rp, int width, int height) {
  draw_shared_gps(cr, rp, width, height, false);
}
