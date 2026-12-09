#include "tpms-render.h"
#include "theme-style.h"
#include "cairo-misc.h"
#include "units.h"
#include <stdio.h>

static void draw_tpms_car(cairo_t *cr, double w, double h, const TPMSPanel *rp) {
  cairo_save(cr);
  cairo_translate(cr,w/2,h/2);
  double scale = MIN(w*0.20/(64*1.15),h*0.72/170);
  cairo_scale(cr,scale*1.15,scale);
  cairo_move_to(cr,-18,-83);
  cairo_curve_to(cr,-29,-80,-32,-51,-26,-28);
  cairo_curve_to(cr,-21,-5,-22,17,-27,40);
  cairo_curve_to(cr,-30,62,-24,78,-17,81);
  cairo_curve_to(cr,-7,85,7,85,17,81);
  cairo_curve_to(cr,24,78,30,62,27,40);
  cairo_curve_to(cr,22,17,21,-5,25,-28);
  cairo_curve_to(cr,32,-51,29,-80,18,-83);
  cairo_close_path(cr); set_rgba(cr,ANALOG_CAR_BODY,1); cairo_fill_preserve(cr);
  set_rgba(cr,ANALOG_CAR_OUTLINE,1); cairo_stroke(cr);
  cairo_move_to(cr,-20,-24); cairo_line_to(cr,20,-24);
  cairo_line_to(cr,16,-5); cairo_line_to(cr,-16,-5); cairo_close_path(cr);
  cairo_move_to(cr,-16,24); cairo_line_to(cr,16,24);
  cairo_line_to(cr,21,57); cairo_line_to(cr,-21,57); cairo_close_path(cr);
  set_rgba(cr,ANALOG_BACKGROUND,1); cairo_fill_preserve(cr);
  set_rgba(cr,ANALOG_DETAIL_OUTLINE,1); cairo_stroke(cr);
  /* Tire outlines double as warning indicators; unavailable is distinct. */
  cairo_set_line_width(cr,1.5);
  for (int i=0;i<4;i++) {
    const TPMSSample *sample = &rp->samples[i];
    bool warn = sample->available && (sample->state == TIMEOUT ||
        sample->color != rp->base.foreground_color ||
        (sample->leak_available && sample->leak == 1));
    cairo_rectangle(cr,i%2 ? 25 : -34,i<2 ? -58 : 38,9,24);
    set_rgba(cr,warn ? ANALOG_TIRE_WARNING_FILL : ANALOG_TIRE_FILL,1); cairo_fill_preserve(cr);
    set_rgba(cr,warn ? ANALOG_TIRE_WARNING_OUTLINE : sample->available ? ANALOG_DETAIL_OUTLINE : ANALOG_TIRE_STALE_OUTLINE,1);
    cairo_stroke(cr);
  }
  cairo_restore(cr);
}

void draw_analog_tpms(cairo_t *cr, const TPMSPanel *rp, double w, double h) {
  analog_face(cr, w, h);
  draw_tpms_car(cr, w, h, rp);
  draw_shared_tpms(cr, rp, w, h, true);
}
