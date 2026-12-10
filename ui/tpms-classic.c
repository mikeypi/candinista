#include "tpms-render.h"

void draw_classic_tpms(cairo_t *cr, const TPMSPanel *rp, double w, double h) {
  draw_tpms_car(cr, w, h, rp);
  draw_shared_tpms(cr, rp, w, h);
}
