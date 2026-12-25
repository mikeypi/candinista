#include "linear-render.h"
#include "theme-style.h"
#include <assert.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cairo-misc.h"
#include "panel.h"
#include "panel_specs.h"
#include "units.h"

void draw_analog_linear(cairo_t *cr, const LinearPanel *p, int width, int height) {
  bool vertical = p->base.type == VERTICAL_LINEAR_PRESSURE_PANEL ||
                  p->base.type == VERTICAL_LINEAR_TEMPERATURE_PANEL;
  double w = vertical ? 240 : 340, h = vertical ? 340 : 260;
  if (!cairo_scale_to_fit(cr, width, height, w, h)) return;
  analog_face(cr, &p->base, w, h);
  double span = p->max-p->min;
  bool valid = isfinite(span) && span > 0;
  double x = vertical ? 42 : 30, y = 65, length = vertical ? 170 : 280;
  set_rgba(cr, panel_theme_rgb(&p->base, COLOR_INACTIVE), 1);
  cairo_rectangle(cr,x,y,vertical ? 24 : length,vertical ? length : 24); cairo_fill(cr);
  if (valid && p->base.low_warn != p->base.high_warn) {
    double lo = CLAMP((p->base.low_warn-p->min)/span,0,1);
    double hi = CLAMP((p->base.high_warn-p->min)/span,0,1);
    set_rgba(cr, panel_theme_rgb(&p->base, COLOR_LOW_WARNING), 1);
    if (vertical) cairo_rectangle(cr,x,y+length*(1-lo),5,length*lo);
    else cairo_rectangle(cr,x,y,length*lo,5);
    cairo_fill(cr);
    set_rgba(cr, panel_theme_rgb(&p->base, COLOR_HIGH_WARNING), 1);
    if (vertical) cairo_rectangle(cr,x,y,5,length*(1-hi));
    else cairo_rectangle(cr,x+length*hi,y,length*(1-hi),5);
    cairo_fill(cr);
  }
  if (valid) {
    double ticks[8]; int n = vfd_ticks(p->min,p->max,ticks);
    set_rgba(cr,panel_theme_rgb(&p->base, COLOR_FOREGROUND),1); theme_font(cr,&p->base,12,false);
    for (int i=0;i<=40;i++) {
      double f=i/40.0, a=vertical ? y+length*(1-f) : x+length*f;
      cairo_set_line_width(cr,0.8);
      if (vertical) { cairo_move_to(cr,x+27,a); cairo_line_to(cr,x+32,a); }
      else { cairo_move_to(cr,a,y+28); cairo_line_to(cr,a,y+33); }
      cairo_stroke(cr);
    }
    for (int i=0;i<n;i++) {
      double f=(ticks[i]-p->min)/span, a=vertical ? y+length*(1-f) : x+length*f;
      char text[32]; snprintf(text,sizeof text,"%.4g",convert_units(ticks[i], p->units));
      cairo_set_line_width(cr,1.5);
      if (vertical) { cairo_move_to(cr,x+27,a); cairo_line_to(cr,x+38,a); cairo_stroke(cr); draw_text(cr,x+43,a+4,text,TEXT_LEFT); }
      else { cairo_move_to(cr,a,y+28); cairo_line_to(cr,a,y+40); cairo_stroke(cr); draw_text(cr,a,y+55,text,TEXT_CENTER); }
    }
    if (p->sample.state != TIMEOUT && isfinite(p->sample.value)) {
      double f=CLAMP((p->sample.value-p->min)/span,0,1);
      set_rgba(cr, panel_theme_rgb(&p->base,
          p->sample.color_role == COLOR_FOREGROUND ? COLOR_ACCENT : p->sample.color_role), 1);
      if (vertical) { double a=y+length*(1-f); cairo_move_to(cr,x-6,a-5); cairo_line_to(cr,x+30,a); cairo_line_to(cr,x-6,a+5); }
      else { double a=x+length*f; cairo_move_to(cr,a-5,y-6); cairo_line_to(cr,a,y+30); cairo_line_to(cr,a+5,y-6); }
      cairo_close_path(cr); cairo_fill(cr);
    }
  }
  set_rgba(cr,panel_theme_rgb(&p->base, COLOR_FOREGROUND),1); theme_font(cr,&p->base,18,false);
  char *label=g_utf8_strup(p->label,-1); cairo_text_extents_t e;
  cairo_text_extents(cr,label,&e); if(e.width>w-30) theme_font(cr,&p->base,18*(w-30)/e.width,false);
  draw_text(cr,w/2,40,label,TEXT_CENTER); g_free(label);
  double cy=vertical ? 280 : 180;
  set_rgba(cr,panel_theme_rgb(&p->base, COLOR_BORDER),1); rounded_rectangle(cr,w/2-52,cy-30,40,104,3); cairo_fill(cr);
  set_rgba(cr,panel_theme_rgb(&p->base, COLOR_BACKGROUND),1); rounded_rectangle(cr,w/2-51,cy-29,38,102,2); cairo_fill(cr);
  char text[80];
  if(p->sample.state==TIMEOUT) snprintf(text,sizeof text,"STALE");
  else if(!isfinite(p->sample.value)) snprintf(text,sizeof text,"--");
  else snprintf(text,sizeof text,p->output_format,convert_units(p->sample.value, p->units));
  theme_font(cr,&p->base,31,true); cairo_text_extents(cr,text,&e);
  if(e.width>94) theme_font(cr,&p->base,31*94/e.width,true);
  set_rgba(cr,panel_theme_rgb(&p->base,p->sample.color_role),1); draw_text(cr,w/2,cy,text,TEXT_CENTER);
  theme_font(cr,&p->base,16,false); set_rgba(cr,panel_theme_rgb(&p->base, COLOR_FOREGROUND),1);
  draw_text(cr,w/2,cy+34,str_from_unit_enum(p->units),TEXT_CENTER);
}
