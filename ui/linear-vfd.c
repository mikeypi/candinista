#include "linear-render.h"

void draw_vfd_linear(cairo_t *cr, const LinearPanel *p, int width, int height) {
  draw_segmented_linear(cr, p, width, height, true);
}
