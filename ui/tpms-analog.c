#include "tpms-render.h"
#include "theme-style.h"
#include "cairo-misc.h"
#include "units.h"
#include <stdio.h>

void draw_analog_tpms(cairo_t *cr, const TPMSPanel *rp, double w, double h) {
  analog_face(cr, &rp->base, w, h);
  draw_tpms_car(cr, w, h, rp);
  draw_shared_tpms(cr, rp, w, h);
}
