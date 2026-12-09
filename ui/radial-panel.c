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

/* Existing gauge geometry was designed around a 300 x 300 cell. */
#define RADIAL_LOGICAL_SIZE 300.0
#define XOFFSET 0
#define YOFFSET 10

static bool radial_update(Panel *p) {
  RadialPanel *rp = (RadialPanel *)p;
  return panel_update_value(p, rp->units, &rp->sample);
}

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

static void draw_analog_radial(cairo_t *cr, const RadialPanel *rp) {
  const double c = 150, start = 3*M_PI/4, sweep = 3*M_PI/2;
  const unsigned int ivory = 0xe2ddc8, orange = 0xf28a36;
  double value = rp->sample.value, span = rp->max-rp->min;
  bool range_ok = isfinite(span) && span > 0;
  bool warning = rp->sample.state == TIMEOUT ||
      rp->sample.color != rp->base.foreground_color;
  unsigned int reading = warning ? rp->sample.color : ivory;
  set_rgba(cr, 0x454545, 1);
  cairo_arc(cr,c,c,140,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr, 0x262626, 1);
  cairo_arc(cr,c,c,137,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr,0x858585,0.80); cairo_set_line_width(cr,1.4);
  cairo_arc(cr,c,c,138,3.5,5.5); cairo_stroke(cr);
  set_rgba(cr, 0x111211, 1);
  cairo_arc(cr,c,c,129,0,2*M_PI); cairo_fill(cr);
  if (range_ok && rp->base.low_warn != rp->base.high_warn) {
    double lo = (rp->base.low_warn-rp->min)/span;
    double hi = (rp->base.high_warn-rp->min)/span;
    cairo_set_line_width(cr, 5);
    if (isfinite(lo) && lo > 0) {
      set_rgba(cr, 0xd34a32, 1);
      cairo_arc(cr,c,c,124,start,start+sweep*CLAMP(lo,0,1)); cairo_stroke(cr);
    }
    if (isfinite(hi) && hi < 1) {
      set_rgba(cr, 0xd34a32, 1);
      cairo_arc(cr,c,c,124,start+sweep*CLAMP(hi,0,1),start+sweep); cairo_stroke(cr);
    }
  }
  cairo_select_font_face(cr,"Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_BOLD);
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
      char text[32]; snprintf(text,sizeof text,"%.4g",major[i]);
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
    set_rgba(cr,orange,1);
    cairo_move_to(cr,-17,-5.5); cairo_line_to(cr,111,-0.7);
    cairo_line_to(cr,111,0.7); cairo_line_to(cr,-17,5.5);
    cairo_close_path(cr); cairo_fill(cr); cairo_restore(cr);
  }
  set_rgba(cr,0x555555,1); cairo_arc(cr,c,c,11,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr,0x303030,1); cairo_arc(cr,c,c,8,0,2*M_PI); cairo_fill(cr);
  set_rgba(cr,0x777777,0.7); cairo_set_line_width(cr,1);
  cairo_arc(cr,c,c,9,3.5,5.5); cairo_stroke(cr);
  set_rgba(cr,0x424242,1); rounded_rectangle(cr,105,215,36,90,3); cairo_fill(cr);
  set_rgba(cr,0x050505,1); rounded_rectangle(cr,106,216,34,88,2); cairo_fill(cr);
  char text[80];
  if (rp->sample.state == TIMEOUT) snprintf(text,sizeof text,"STALE");
  else if (!isfinite(value)) snprintf(text,sizeof text,"--");
  else snprintf(text,sizeof text,rp->output_format,value);
  set_rgba(cr,reading,1); cairo_set_font_size(cr,28);
  analog_center_text(cr,c,233,text,80);
}

void draw_radial_gauge_panel(GtkDrawingArea *area, cairo_t *cr, int width,
                             int height, gpointer user_data) {
  (void)area;
  RadialPanel *rp = *(RadialPanel **)user_data;
  assert(NULL != rp);


  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  if (!begin_panel_content(cr, width, height, RADIAL_LOGICAL_SIZE, RADIAL_LOGICAL_SIZE,
                           rp->sample.available))
    return;

  const double center = RADIAL_LOGICAL_SIZE / 2.0;
  double value = rp->sample.value;
  int foreground_color = rp->sample.color;

  if (rp->base.theme == DISPLAY_ANALOG_1970S) {
    draw_analog_radial(cr, rp);
    cairo_restore(cr);
    return;
  }

  if (rp->base.theme == DISPLAY_JAPANESE_VFD) {
    foreground_color = vfd_color(&rp->base, foreground_color, rp->sample.state);
    double t = rp->max > rp->min ? CLAMP((value - rp->min) / (rp->max - rp->min), 0.0, 1.0) : 0.0;
    if (!isfinite(t)) t = 0;
    /* Reserve the outer ring for scale labels, independent of the classic arc. */
    const double start = 3.0 * M_PI / 4.0;
    const double sweep = 3.0 * M_PI / 2.0;
    const double radius = 108.0;
    cairo_translate(cr, 0, 6);
    const double step = sweep / rp->segment_count;
    for (int i = 0; i < rp->segment_count; ++i) {
      cairo_save(cr);
      cairo_translate(cr, center, center);
      cairo_rotate(cr, start + (i + 0.5) * step);
      const double length = (i + 1) % 5 == 0 ? 29.0 : 24.0;
      draw_vfd_segment(cr, radius + 12 - length, -5.5, length, 11,
                       foreground_color, t >= (i + 1.0) / rp->segment_count,
                       rp->base.glow);
      cairo_restore(cr);
    }

    cairo_save(cr);
    set_rgba(cr, foreground_color, 0.75);
    set_label_font(cr, 14.4);
    if (isfinite(rp->min) && isfinite(rp->max) && rp->max > rp->min) {
      double ticks[8];
      int count = vfd_ticks(rp->min, rp->max, ticks);
      /* Always show both endpoints; suppress nearby interior labels. */
      double previous = 0.0;
      for (int i = -1; i <= count; ++i) {
        double v = i < 0 ? rp->min : i == count ? rp->max : ticks[i];
        double f = (v - rp->min) / (rp->max - rp->min);
        if (i >= 0 && i < count && (f - previous < 0.12 || f > 0.88))
          continue;
        previous = f;
        double a = start + f * sweep;
        double x = cos(a), y = sin(a);
        cairo_move_to(cr, center + 122*x, center + 122*y);
        cairo_line_to(cr, center + 126*x, center + 126*y);
        cairo_set_line_width(cr, 1.3);
        cairo_stroke(cr);
        char text[32];
        snprintf(text, sizeof text, "%.4g", v);
        cairo_text_extents_t ext;
        cairo_text_extents(cr, text, &ext);
        double tx = CLAMP(center + (133 + ext.width/2*fabs(x) + ext.height/2*fabs(y))*x, 5 + ext.width/2, 295 - ext.width/2);
        double ty = CLAMP(center + (133 + ext.width/2*fabs(x) + ext.height/2*fabs(y))*y, 5 + ext.height/2 - 6, 295 - ext.height/2 - 6);
        cairo_move_to(cr, tx - ext.x_bearing - ext.width/2,
                      ty - ext.y_bearing - ext.height/2);
        cairo_show_text(cr, text);
      }
    }
    char *label = g_utf8_strup(rp->label, -1);
    set_label_font(cr, 18);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, label, &ext);
    if (ext.width > 140) set_label_font(cr, 18 * 140 / ext.width);
    draw_text(cr, center, 113, label, TEXT_CENTER);
    g_free(label);
    set_label_font(cr, 17);
    draw_text(cr, center, 215, str_from_unit_enum(rp->units), TEXT_CENTER);
    cairo_restore(cr);
    draw_formatted_value(cr, center, 181, value, rp->output_format,
                         DEFAULT_VALUE_FONT_SIZE - 10, VALUE_COMPACT,
                         foreground_color, true, false);
    cairo_restore(cr);
    return;
  }

  set_rgba(cr, foreground_color, 1.0);

  /* gauge arc */
  cairo_set_line_width(cr, 3.0);
  cairo_arc(cr, center, center, rp->radius + 10, rp->start_angle,
            rp->end_angle);
  cairo_stroke(cr);

  /* illuminated segments */
  cairo_set_line_width(cr, 7.0);

  double t = CLAMP((value - rp->min) / (rp->max - rp->min), 0.0, 1.0);
  double angle = rp->start_angle + t * (rp->end_angle - rp->start_angle);

  for (int i = 0; i < rp->segment_count; i++) {
    if (angle < rp->arc_segments[i].arc_end_angle) {
      set_rgba(cr, foreground_color, 0.14);
    } else {
      set_rgba(cr, foreground_color, 1.0);
    }

    cairo_arc(cr, center, center, rp->radius + 2,
              rp->arc_segments[i].arc_start_angle,
              rp->arc_segments[i].arc_end_angle);

    cairo_stroke(cr);
  }

#define ID 11
#define OD 18

  if ((!isnan(rp->base.low_warn)) && (!isnan(rp->base.high_warn)) &&
      (!isnan(rp->min)) && (!isnan(rp->max))) {

    t = CLAMP((rp->base.low_warn - rp->min) / (rp->max - rp->min), 0.0, 1.0);
    double range_start =
        rp->start_angle + t * (rp->end_angle - rp->start_angle);

    t = CLAMP((rp->base.high_warn - rp->min) / (rp->max - rp->min), 0.0, 1.0);
    double range_end = rp->start_angle + t * (rp->end_angle - rp->start_angle);

    double x1 = center + (rp->radius + ID) * cos(range_end);
    double y1 = center + (rp->radius + ID) * sin(range_end);

    set_rgba(cr, foreground_color, 1.0);

    cairo_new_sub_path(cr);

    cairo_arc(cr, center, center, rp->radius + ID, range_start,
              range_end);

    cairo_line_to(cr, x1, y1);

    cairo_arc_negative(cr, center, center, rp->radius + OD,
                       range_end, range_start);

    cairo_close_path(cr);
    cairo_fill(cr);
  }

  /*
   * Draw labels and current value
   */
  draw_units(cr, 238 + XOFFSET, 85 + YOFFSET, rp->units, foreground_color);
  draw_scale_value(cr, 255 + XOFFSET, 248 + YOFFSET, rp->max, 3,
                   foreground_color);
  draw_scale_value(cr, 60 + XOFFSET, 165 + YOFFSET, rp->min, 2,
                   foreground_color);
  draw_label(cr, 70 + XOFFSET, 210 + YOFFSET, rp->label, foreground_color);

  cairo_set_line_width(cr, 1.0);

  draw_formatted_value(cr, center, 160 + YOFFSET, value,
                       rp->output_format, DEFAULT_VALUE_FONT_SIZE - 10,
                       VALUE_COMPACT, foreground_color, true, true);
  cairo_restore(cr);
}

static bool radial_finalize(Panel *p) {
  RadialPanel *lg = (RadialPanel *)p;
  if ((0 == lg->max) && (0 == lg->min)) {
    fprintf(stderr, "error: max and min not specified for radial gauge\n");
  }

  if (lg->min > lg->max) {
    fprintf(stderr, "error: min greater than max for radial gauge\n");
  }

  lg->radius = DEFAULT_RADIUS;
  lg->start_angle = DEFAULT_START_ANGLE;
  lg->end_angle = DEFAULT_END_ANGLE;
  lg->segment_count = DEFAULT_SEGMENT_COUNT;
  lg->segment_gap_size = DEFAULT_SEGMENT_GAP_SIZE;

  lg->arc_segments =
      (arc_segment *)malloc(lg->segment_count * sizeof(arc_segment));

  if (!lg->arc_segments) return false;

  for (int i = 0; i < lg->segment_count; i++) {
    double size_subarc_angle =
        (lg->end_angle - lg->start_angle) / lg->segment_count;
    lg->arc_segments[i].arc_start_angle =
        lg->start_angle + i * size_subarc_angle;
    lg->arc_segments[i].arc_end_angle = lg->arc_segments[i].arc_start_angle +
                                        size_subarc_angle -
                                        lg->segment_gap_size;
  }
  return true;
}

static void radial_destroy(Panel *p) {
  free(((RadialPanel *)p)->arc_segments);
}

static const struct PanelVTable radial_vtable = {
    .finalize = radial_finalize,
    .destroy = radial_destroy,
    .update = radial_update,
    .draw = draw_radial_gauge_panel,
};

Panel *create_radial_gauge_panel(void) {
  RadialPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &radial_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
