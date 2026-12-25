#include "radial-render.h"
#include "cairo-misc.h"
#include "theme-style.h"
#include "units.h"
#include <math.h>
#include <stdio.h>

/* Analog dial coordinates are independent of the VFD and classic layouts. */
static void analog_center_text(cairo_t *cr, double x, double y,
                               const char *text, double max_width) {
  cairo_text_extents_t e;
  cairo_save(cr);
  cairo_text_extents(cr, text, &e);
  if (e.width > max_width) {
    cairo_matrix_t m;
    cairo_get_font_matrix(cr, &m);
    cairo_matrix_scale(&m, max_width / e.width, max_width / e.width);
    cairo_set_font_matrix(cr, &m);
    cairo_text_extents(cr, text, &e);
  }
  cairo_move_to(cr, x-e.x_bearing-e.width/2, y-e.y_bearing-e.height/2);
  cairo_show_text(cr, text);
  cairo_restore(cr);
}

void draw_analog_radial(cairo_t *cr, const RadialPanel *rp) {
  const double c = 150, start = 3*M_PI/4, sweep = 3*M_PI/2;
  const Panel *p = &rp->base;
  const unsigned int ivory = panel_theme_rgb(p, COLOR_FOREGROUND);
  const unsigned int orange = panel_theme_rgb(p, COLOR_ACCENT);
  double value = rp->sample.value, span = rp->max-rp->min;
  bool range_ok = isfinite(span) && span > 0;
  unsigned int reading = panel_theme_rgb(p, rp->sample.color_role);
  set_rgba(cr, panel_theme_rgb(p, COLOR_BORDER), 1);
  cairo_arc(cr,c,c,140,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr, panel_theme_rgb(p, COLOR_INACTIVE), 1);
  cairo_arc(cr,c,c,137,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr,panel_theme_rgb(p, COLOR_SECONDARY),0.80); cairo_set_line_width(cr,1.4);
  cairo_arc(cr,c,c,138,3.5,5.5); cairo_stroke(cr);
  set_rgba(cr, panel_theme_rgb(p, COLOR_BACKGROUND), 1);
  cairo_arc(cr,c,c,129,0,2*M_PI); cairo_fill(cr);
  if (range_ok && rp->base.low_warn != rp->base.high_warn) {
    double lo = (rp->base.low_warn-rp->min)/span;
    double hi = (rp->base.high_warn-rp->min)/span;
    cairo_set_line_width(cr, 5);
    if (isfinite(lo) && lo > 0) {
      set_rgba(cr, panel_theme_rgb(p, COLOR_LOW_WARNING), 1);
      cairo_arc(cr,c,c,124,start,start+sweep*CLAMP(lo,0,1)); cairo_stroke(cr);
    }
    if (isfinite(hi) && hi < 1) {
      set_rgba(cr, panel_theme_rgb(p, COLOR_HIGH_WARNING), 1);
      cairo_arc(cr,c,c,124,start+sweep*CLAMP(hi,0,1),start+sweep); cairo_stroke(cr);
    }
  }
  cairo_select_font_face(cr,THEME_ANALOG_LABEL_FONT,CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_BOLD);
  cairo_set_font_size(cr,16);
  set_rgba(cr,ivory,1);
  if (range_ok) {
    double ticks[8], major[10];
    int n = vfd_ticks(rp->min,rp->max,ticks), count = 1;
    major[0] = rp->min;
    for (int i=0;i<n;i++) {
      double f=(ticks[i]-rp->min)/span;
      if (f>0.09 && f<0.91 && (ticks[i]-major[count-1])/span>0.09)
        major[count++]=ticks[i];
    }
    major[count++]=rp->max;
    /* Uniform minor interval, derived from the natural major scale. */
    double step = n >= 2 ? (ticks[1]-ticks[0])/10.0 : span/40.0;
    if (isfinite(step) && step > 0) {
      double first = ceil(rp->min/step)*step;
      for (int j=0;j<100;j++) {
        double v=first+j*step;
        if (v>rp->max) break;
        bool major_tick=false;
        for (int k=0;k<count;k++)
          if (fabs(v-major[k]) < step*0.01) major_tick=true;
        if (major_tick) continue;
        double a=start+sweep*(v-rp->min)/span;
        cairo_set_line_width(cr,1);
        cairo_move_to(cr,c+120*cos(a),c+120*sin(a));
        cairo_line_to(cr,c+114*cos(a),c+114*sin(a)); cairo_stroke(cr);
      }
    }
    for (int i=0;i<count;i++) {
      double a=start+sweep*(major[i]-rp->min)/span;
      cairo_set_line_width(cr,2);
      cairo_move_to(cr,c+120*cos(a),c+120*sin(a));
      cairo_line_to(cr,c+106*cos(a),c+106*sin(a)); cairo_stroke(cr);
      char text[32]; snprintf(text,sizeof text,"%.4g",convert_units(major[i], rp->units));
      analog_center_text(cr,c+88*cos(a),c+88*sin(a),text,45);

    }
  }
  char *label=g_utf8_strup(rp->label,-1);
  cairo_set_font_size(cr,17);
  analog_center_text(cr,c,181,label,112); g_free(label);
  cairo_set_font_size(cr,15);
  analog_center_text(cr,c,198,str_from_unit_enum(rp->units),100);
  if (range_ok && isfinite(value) && rp->sample.state != TIMEOUT) {
    cairo_save(cr); cairo_translate(cr,c,c);
    cairo_rotate(cr,start+sweep*CLAMP((value-rp->min)/span,0,1));
    set_rgba(cr, rp->sample.color_role != COLOR_FOREGROUND ? reading : orange, 1);
    cairo_move_to(cr,-17,-5.5); cairo_line_to(cr,111,-0.7);
    cairo_line_to(cr,111,0.7); cairo_line_to(cr,-17,5.5);
    cairo_close_path(cr); cairo_fill(cr); cairo_restore(cr);
  }
  set_rgba(cr,panel_theme_rgb(p, COLOR_BORDER),1); cairo_arc(cr,c,c,11,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr,panel_theme_rgb(p, COLOR_INACTIVE),1); cairo_arc(cr,c,c,8,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr,panel_theme_rgb(p, COLOR_SECONDARY),0.7); cairo_set_line_width(cr,1);
  cairo_arc(cr,c,c,9,3.5,5.5); cairo_stroke(cr);
  set_rgba(cr,panel_theme_rgb(p, COLOR_BORDER),1); rounded_rectangle(cr,105,215,36,90,3); cairo_fill(cr);
  set_rgba(cr,panel_theme_rgb(p, COLOR_BACKGROUND),1); rounded_rectangle(cr,106,216,34,88,2); cairo_fill(cr);
  char text[80];
  if (rp->sample.state == TIMEOUT) snprintf(text,sizeof text,"STALE");
  else if (!isfinite(value)) snprintf(text,sizeof text,"--");
  else snprintf(text,sizeof text,rp->output_format,convert_units(value, rp->units));
  set_rgba(cr,reading,1); cairo_set_font_size(cr,28);
  analog_center_text(cr,c,233,text,80);
}
