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

/* Draw in logical coordinates, extending the bar vertically in tall cells. */
static void draw_vertical_content(cairo_t *cr, const LinearPanel *p,
                                  int width, int height, bool vfd) {
  double scale = fmin(width / 240.0, height / 340.0);
  double w = width / scale, h = height / scale;
  double x = (w - 200.0) / 2.0 + 15.0;
  double top = 60.0, bottom = h - 115.0;
  double step = (bottom - top) / p->bargraph_segment_count;
  unsigned int color = panel_theme_rgb(&p->base, p->sample.color_role);
  cairo_scale(cr, scale, scale);
  cairo_set_line_width(cr, 2.0);
  set_rgba(cr, color, 1.0);
  for (int i = 0; i < p->bargraph_segment_count; ++i) {
    double y = bottom - (i + 1) * step + 2.0;
    double sh = step - 4.0;
    if (vfd) {
      draw_vfd_segment(cr, &p->base, x, y, 60, sh, color, p->sample.value > p->bargraph_segments[i].max, p->base.glow);
      set_rgba(cr, color, 1.0);
      continue;
    }
    if (p->sample.value > p->bargraph_segments[i].max && sh > 4.0) {
      cairo_rectangle(cr, x + 2, y + 2, 56, sh - 4);
      cairo_fill(cr);
    }
    set_rgba(cr, panel_theme_rgb(&p->base, COLOR_INACTIVE), 1.0);
    cairo_rectangle(cr, x, y, 60, sh);
    cairo_stroke(cr);
    set_rgba(cr, color, 1.0);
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
      snprintf(text, sizeof text, "%.4g", convert_units(ticks[i], p->units));
      set_label_font(cr, 15);
      draw_text(cr, x+82, y+5, text, TEXT_LEFT);
    } else
      draw_scale_value(cr, x + 165, y + 8,
                       convert_units(p->min + fraction * (p->max - p->min), p->units), 4, color);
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
  draw_formatted_value(cr, w / 2.0, h - 45.0, convert_units(p->sample.value, p->units),
                       p->output_format, 48.0, VALUE_STANDARD, color, true, !vfd);
  draw_units(cr, w - 20.0, h - 12.0, p->units, color);
}

void draw_segmented_linear(cairo_t *cr, const LinearPanel *rp, int width, int height, bool vfd) {
  if (rp->base.type == VERTICAL_LINEAR_PRESSURE_PANEL ||
      rp->base.type == VERTICAL_LINEAR_TEMPERATURE_PANEL) {
    draw_vertical_content(cr, rp, width, height, vfd);
    return;
  }
  int i;
  double value = rp->sample.value;
  unsigned int foreground_color = panel_theme_rgb(&rp->base, rp->sample.color_role);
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
      draw_vfd_segment(cr, &rp->base, x + 1, 25 + extra_y * 0.10, w - 3, 48,
                       foreground_color, value > segment->max, rp->base.glow);
      set_rgba(cr, foreground_color, 1.0);
      continue;
    }
    if (value > segment->max && w > 4.0 && h > 4.0) {
      cairo_rectangle(cr, x + 2, y + 2, w - 4, h - 4);
      cairo_fill(cr);
    }
    set_rgba(cr, panel_theme_rgb(&rp->base, COLOR_INACTIVE), 1.0);
    cairo_rectangle(cr, x, y, w, h);
    cairo_stroke(cr);
    set_rgba(cr, foreground_color, 1.0);
  }

  if (vfd) {
    double ticks[8];
    int count = vfd_ticks(rp->min, rp->max, ticks);
    for (int j = 0; j < count; ++j) {
      double f = (ticks[j]-rp->min)/(rp->max-rp->min);
      double x = 20 + f * (logical_width - 40);
      double y = 79 + extra_y * 0.10;
      char tick[32];
      snprintf(tick, sizeof tick, "%.4g", convert_units(ticks[j], rp->units));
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
                       convert_units(value, rp->units), rp->output_format, DEFAULT_VALUE_FONT_SIZE,
                       VALUE_STANDARD, foreground_color, true, !vfd);
}
