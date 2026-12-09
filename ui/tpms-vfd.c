#include "tpms-render.h"

void draw_vfd_tpms(cairo_t *cr, const TPMSPanel *rp, double w, double h) {
  draw_divided_tpms(cr, rp, w, h);
}
