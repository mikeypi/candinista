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

static bool linear_update(Panel *p) {
  LinearPanel *rp = (LinearPanel *)p;
  return panel_update_value(p, rp->units, &rp->sample);
}

/* Draw in logical coordinates, extending the bar vertically in tall cells. */
static void draw_vertical_content(cairo_t *cr, const LinearPanel *p,
                                  int width, int height) {
  double scale = fmin(width / 240.0, height / 340.0);
  double w = width / scale, h = height / scale;
  double x = (w - 200.0) / 2.0 + 15.0;
  double top = 60.0, bottom = h - 115.0;
  double step = (bottom - top) / p->bargraph_segment_count;
  bool vfd = p->base.theme == DISPLAY_JAPANESE_VFD;
  int color = vfd ? vfd_color(&p->base, p->sample.color, p->sample.state) : p->sample.color;
  cairo_scale(cr, scale, scale);
  cairo_set_line_width(cr, 2.0);
  set_rgba(cr, color, 1.0);
  for (int i = 0; i < p->bargraph_segment_count; ++i) {
    double y = bottom - (i + 1) * step + 2.0;
    double sh = step - 4.0;
    if (vfd) {
      draw_vfd_segment(cr, x, y, 60, sh, color, p->sample.value > p->bargraph_segments[i].max, p->base.glow);
      set_rgba(cr, color, 1.0);
      continue;
    }
    if (p->sample.value > p->bargraph_segments[i].max && sh > 4.0) {
      cairo_rectangle(cr, x + 2, y + 2, 56, sh - 4);
      cairo_fill(cr);
    }
    cairo_rectangle(cr, x, y, 60, sh);
    cairo_stroke(cr);
  }
  double ticks[8];
  int count = vfd ? vfd_ticks(p->min, p->max, ticks) : 5;
  for (int i = 0; i < count; ++i) {
    double fraction = vfd ? (ticks[i]-p->min)/(p->max-p->min) : i / 4.0;
    double y = bottom - fraction * (bottom - top);
    cairo_move_to(cr, x + 65, y);
    cairo_line_to(cr, x + 75, y);
    cairo_stroke(cr);
    if (vfd) {
      char text[32];
      snprintf(text, sizeof text, "%.4g", ticks[i]);
      set_label_font(cr, 15);
      draw_text(cr, x+82, y+5, text, TEXT_LEFT);
    } else
      draw_scale_value(cr, x + 165, y + 8,
                       p->min + fraction * (p->max - p->min), 4, color);
  }
  const double label_size = vfd ? 18.0 : DEFAULT_LABEL_FONT_SIZE;
  if (vfd) set_rgba(cr, color, 0.75);
  set_label_font(cr, label_size);
  char *label = vfd ? g_utf8_strup(p->label, -1) : g_strdup(p->label);
  cairo_text_extents_t ext;
  cairo_text_extents(cr, label, &ext);
  if (ext.width > w - 30.0)
    set_label_font(cr, label_size * (w - 30.0) / ext.width);
  cairo_text_extents(cr, label, &ext);
  draw_ink_aligned_text(cr, (w - ext.width) / 2.0, 38.0, label, false);
  g_free(label);
  draw_formatted_value(cr, w / 2.0, h - 45.0, p->sample.value,
                       p->output_format, 48.0, VALUE_STANDARD, color, true, !vfd);
  draw_units(cr, w - 20.0, h - 12.0, p->units, color);
}

static void draw_analog_linear(cairo_t *cr, const LinearPanel *p, int width, int height) {
  bool vertical = p->base.type == VERTICAL_LINEAR_PRESSURE_PANEL ||
                  p->base.type == VERTICAL_LINEAR_TEMPERATURE_PANEL;
  double w = vertical ? 240 : 340, h = vertical ? 340 : 260;
  if (!cairo_scale_to_fit(cr, width, height, w, h)) return;
  analog_face(cr, w, h);
  double span = p->max-p->min;
  bool valid = isfinite(span) && span > 0;
  double x = vertical ? 42 : 30, y = 65, length = vertical ? 170 : 280;
  set_rgba(cr, 0x080808, 1);
  cairo_rectangle(cr,x,y,vertical ? 24 : length,vertical ? length : 24); cairo_fill(cr);
  if (valid && p->base.low_warn != p->base.high_warn) {
    double lo = CLAMP((p->base.low_warn-p->min)/span,0,1);
    double hi = CLAMP((p->base.high_warn-p->min)/span,0,1);
    set_rgba(cr,0xd34a32,1);
    if (vertical) {
      cairo_rectangle(cr,x,y+length*(1-lo),5,length*lo);
      cairo_rectangle(cr,x,y,5,length*(1-hi));
    } else {
      cairo_rectangle(cr,x,y,length*lo,5);
      cairo_rectangle(cr,x+length*hi,y,length*(1-hi),5);
    }
    cairo_fill(cr);
  }
  if (valid) {
    double ticks[8]; int n = vfd_ticks(p->min,p->max,ticks);
    set_rgba(cr,0xe5dfc9,1); theme_font(cr,&p->base,12,false);
    for (int i=0;i<=40;i++) {
      double f=i/40.0, a=vertical ? y+length*(1-f) : x+length*f;
      cairo_set_line_width(cr,0.8);
      if (vertical) { cairo_move_to(cr,x+27,a); cairo_line_to(cr,x+32,a); }
      else { cairo_move_to(cr,a,y+28); cairo_line_to(cr,a,y+33); }
      cairo_stroke(cr);
    }
    for (int i=0;i<n;i++) {
      double f=(ticks[i]-p->min)/span, a=vertical ? y+length*(1-f) : x+length*f;
      char text[32]; snprintf(text,sizeof text,"%.4g",ticks[i]);
      cairo_set_line_width(cr,1.5);
      if (vertical) { cairo_move_to(cr,x+27,a); cairo_line_to(cr,x+38,a); cairo_stroke(cr); draw_text(cr,x+43,a+4,text,TEXT_LEFT); }
      else { cairo_move_to(cr,a,y+28); cairo_line_to(cr,a,y+40); cairo_stroke(cr); draw_text(cr,a,y+55,text,TEXT_CENTER); }
    }
    if (p->sample.state != TIMEOUT && isfinite(p->sample.value)) {
      double f=CLAMP((p->sample.value-p->min)/span,0,1);
      set_rgba(cr,0xff9238,1);
      if (vertical) { double a=y+length*(1-f); cairo_move_to(cr,x-6,a-5); cairo_line_to(cr,x+30,a); cairo_line_to(cr,x-6,a+5); }
      else { double a=x+length*f; cairo_move_to(cr,a-5,y-6); cairo_line_to(cr,a,y+30); cairo_line_to(cr,a+5,y-6); }
      cairo_close_path(cr); cairo_fill(cr);
    }
  }
  set_rgba(cr,0xe5dfc9,1); theme_font(cr,&p->base,18,false);
  char *label=g_utf8_strup(p->label,-1); cairo_text_extents_t e;
  cairo_text_extents(cr,label,&e); if(e.width>w-30) theme_font(cr,&p->base,18*(w-30)/e.width,false);
  draw_text(cr,w/2,40,label,TEXT_CENTER); g_free(label);
  double cy=vertical ? 280 : 180;
  set_rgba(cr,0x454545,1); rounded_rectangle(cr,w/2-52,cy-30,40,104,3); cairo_fill(cr);
  set_rgba(cr,0x080808,1); rounded_rectangle(cr,w/2-51,cy-29,38,102,2); cairo_fill(cr);
  char text[80];
  if(p->sample.state==TIMEOUT) snprintf(text,sizeof text,"STALE");
  else if(!isfinite(p->sample.value)) snprintf(text,sizeof text,"--");
  else snprintf(text,sizeof text,p->output_format,p->sample.value);
  theme_font(cr,&p->base,31,true); cairo_text_extents(cr,text,&e);
  if(e.width>94) theme_font(cr,&p->base,31*94/e.width,true);
  set_rgba(cr,vfd_color(&p->base,p->sample.color,p->sample.state),1); draw_text(cr,w/2,cy,text,TEXT_CENTER);
  theme_font(cr,&p->base,16,false); set_rgba(cr,0xe5dfc9,1);
  draw_text(cr,w/2,cy+34,str_from_unit_enum(p->units),TEXT_CENTER);
}

void draw_linear_gauge_panel(GtkDrawingArea *area, cairo_t *cr, int width,
                             int height, gpointer user_data) {
  (void)area;
  LinearPanel *rp = *(LinearPanel **)user_data;
  assert(NULL != rp);

  int i;

  double value = rp->sample.value;
  bool vfd = rp->base.theme == DISPLAY_JAPANESE_VFD;
  int foreground_color = vfd ? vfd_color(&rp->base, rp->sample.color, rp->sample.state) : rp->sample.color;

  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  if (!rp->sample.available) {
    cairo_restore(cr);
    return;
  }

  if (rp->base.theme == DISPLAY_ANALOG_1970S) {
    draw_analog_linear(cr, rp, width, height);
    cairo_restore(cr);
    return;
  }

  if (rp->base.type == VERTICAL_LINEAR_PRESSURE_PANEL ||
      rp->base.type == VERTICAL_LINEAR_TEMPERATURE_PANEL) {
    draw_vertical_content(cr, rp, width, height);
    cairo_restore(cr);
    return;
  }

  /* Keep fonts and strokes uniform, but let the bargraph use the width. */
  double scale = fmin(width / 340.0, height / 300.0);
  double logical_width = width / scale;
  double logical_height = height / scale;
  double bar_scale = (logical_width - 40.0) / rp->bargraph_width;
  double extra_y = logical_height - 300.0;
  cairo_scale(cr, scale, scale);

  cairo_set_line_width(cr, 2.0);
  set_rgba(cr, foreground_color, 1.0);

  for (i = 0; i < rp->bargraph_segment_count; i++) {
    const bargraph_segment *segment = &rp->bargraph_segments[i];
    double x = 20.0 + (segment->start_x - rp->bargraph_origin_x) * bar_scale;
    double y = segment->start_y + extra_y * 0.10;
    double w = segment->width * bar_scale;
    double h = segment->height;

    if (vfd) {
      draw_vfd_segment(cr, x + 1, 25 + extra_y * 0.10, w - 3, 48,
                       foreground_color, value > segment->max, rp->base.glow);
      set_rgba(cr, foreground_color, 1.0);
      continue;
    }
    if (value > segment->max && w > 4.0 && h > 4.0) {
      cairo_rectangle(cr, x + 2, y + 2, w - 4, h - 4);
      cairo_fill(cr);
    }
    cairo_rectangle(cr, x, y, w, h);
    cairo_stroke(cr);
  }

  if (vfd) {
    double ticks[8];
    int count = vfd_ticks(rp->min, rp->max, ticks);
    for (int j = 0; j < count; ++j) {
      double f = (ticks[j]-rp->min)/(rp->max-rp->min);
      double x = 20 + f * (logical_width - 40);
      double y = 79 + extra_y * 0.10;
      char tick[32];
      snprintf(tick, sizeof tick, "%.4g", ticks[j]);
      set_rgba(cr, foreground_color, 0.75);
      cairo_move_to(cr, x, y);
      cairo_line_to(cr, x, y+5);
      cairo_stroke(cr);
      set_label_font(cr, 13);
      draw_text(cr, x, y+20, tick, f < 0.08 ? TEXT_LEFT : f > 0.92 ? TEXT_RIGHT : TEXT_CENTER);
    }
  }
  if (vfd)
    draw_vfd_units(cr, logical_width / 2 + 84, 200 + extra_y * 0.60, rp->units, foreground_color);
  else
    draw_units(cr, logical_width - 62.0, 125.0 + extra_y * 0.35, rp->units, foreground_color);

  /* Center the label independently of the available panel width. */
  cairo_save(cr);
  if (vfd) set_rgba(cr, foreground_color, 0.75);
  const double label_size = vfd ? 20.4 : DEFAULT_LABEL_FONT_SIZE;
  set_label_font(cr, label_size);
  char *label = vfd ? g_utf8_strup(rp->label, -1) : g_strdup(rp->label);
  cairo_text_extents_t ext;
  cairo_text_extents(cr, label, &ext);
  if (ext.width > logical_width - 40.0)
    set_label_font(cr, label_size * (logical_width - 40.0) / ext.width);
  cairo_text_extents(cr, label, &ext);
  draw_ink_aligned_text(cr, (logical_width - ext.width) / 2.0,
                        250.0 + extra_y * 0.85, label, false);
  g_free(label);
  cairo_restore(cr);

  draw_formatted_value(cr, logical_width / 2.0, 200.0 + extra_y * 0.60,
                       value, rp->output_format, DEFAULT_VALUE_FONT_SIZE,
                       VALUE_STANDARD, foreground_color, true, !vfd);
  cairo_restore(cr);
}

static bool linear_finalize(Panel *p) {
  LinearPanel *lg = (LinearPanel *)p;
  if ((0 == lg->max) && (0 == lg->min)) {
    fprintf(stderr, "error: max and min not specified for linear gauge\n");
  }

  if (lg->min > lg->max) {
    fprintf(stderr, "error: min greater than max for linear gauge\n");
  }

  lg->bargraph_origin_x = DEFAULT_BARGRAPH_ORIGIN_X;
  lg->bargraph_origin_y = DEFAULT_BARGRAPH_ORIGIN_Y;
  lg->bargraph_width = DEFAULT_BARGRAPH_WIDTH;
  lg->bargraph_height = DEFAULT_BARGRAPH_HEIGHT;
  lg->bargraph_segment_count = DEFAULT_BARGRPAH_SEGMENT_COUNT;

  lg->bargraph_segments = (bargraph_segment *)calloc(lg->bargraph_segment_count,
                                                     sizeof(bargraph_segment));

  if (!lg->bargraph_segments) return false;

  double delta_x = lg->bargraph_width / lg->bargraph_segment_count;
  double total_x = lg->bargraph_origin_x;
  double y;

  for (int i = 0; i < lg->bargraph_segment_count; i++) {
    lg->bargraph_segments[i].width = delta_x;
    lg->bargraph_segments[i].start_x = total_x;
    lg->bargraph_segments[i].start_y = lg->bargraph_origin_y;
    y = sqrt(pow(total_x / lg->bargraph_width, 2) + 1) - 1;
    lg->bargraph_segments[i].height = (y + 0.1) * lg->bargraph_height;
    lg->bargraph_segments[i].max =
        (lg->max - lg->min) * ((double)i / (double)lg->bargraph_segment_count) +
        lg->min;
    total_x += delta_x;
  }
  return true;
}

static void linear_destroy(Panel *p) {
  free(((LinearPanel *)p)->bargraph_segments);
}

static const struct PanelVTable linear_vtable = {
    .finalize = linear_finalize,
    .destroy = linear_destroy,
    .update = linear_update,
    .draw = draw_linear_gauge_panel,
};

Panel *create_linear_gauge_panel(void) {
  LinearPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &linear_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
