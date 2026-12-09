#include "linear-render.h"

void draw_classic_linear(cairo_t *cr, const LinearPanel *p, int width, int height) {
  draw_segmented_linear(cr, p, width, height, false);
}
