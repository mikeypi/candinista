#include <assert.h>
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cairo-misc.h"
#include "panel.h"
#include "panel_specs.h"
#include "units.h"

#define HALTECH_TPMS_PRESSURE_FRONT_LEFT_REGISTER 0
#define HALTECH_TPMS_TEMPERATURE_FRONT_LEFT_REGISTER 1
#define HALTECH_TPMS_BATTERY_VOLTAGE_FRONT_LEFT_REGISTER 2

#define HALTECH_TPMS_PRESSURE_FRONT_RIGHT_REGISTER 3
#define HALTECH_TPMS_TEMPERATURE_FRONT_RIGHT_REGISTER 4
#define HALTECH_TPMS_BATTERY_VOLTAGE_FRONT_RIGHT_REGISTER 5

#define HALTECH_TPMS_PRESSURE_REAR_LEFT_REGISTER 6
#define HALTECH_TPMS_TEMPERATURE_REAR_LEFT_REGISTER 7
#define HALTECH_TPMS_BATTERY_VOLTAGE_REAR_LEFT_REGISTER 8

#define HALTECH_TPMS_PRESSURE_REAR_RIGHT_REGISTER 9
#define HALTECH_TPMS_TEMPERATURE_REAR_RIGHT_REGISTER 10
#define HALTECH_TPMS_BATTERY_VOLTAGE_REAR_RIGHT_REGISTER 11

static bool tpms_update(Panel *p) {
  TPMSPanel *rp = (TPMSPanel *)p;
  bool changed = false;
  for (unsigned int i = 0; i < 4; i++) {
    TPMSSample *sample = &rp->samples[i];
    unsigned int start = i * 3;
    if (p->data_register_id_count < start + 3)
      continue;
    double values[3];
    guint64 revision;
    register_state state = register_read_group_revision(p->data_register_ids + start, 3, values, &revision);
    if (!panel_revision_changed(&rp->groups[i], revision, state))
      continue;
    changed = true;
    sample->available = false;
    if (state == STALE)
      continue;
    sample->pressure = convert_units(values[0], rp->pressure_units);
    sample->temperature = convert_units(values[1], rp->temperature_units);
    sample->battery_voltage = values[2];
    sample->color = state == TIMEOUT ? p->timeout_warn_color
                                     : get_fg_color(p, sample->pressure);
    sample->available = true;
  }
  return changed;
}

static void draw_tpms_sub_panel(cairo_t *cr, TPMSPanel *rp,
                                int panel_number, bool top, bool right,
                                double w, double h) {
  const TPMSSample *sample = &rp->samples[panel_number];
  const double margin = 12.0, gap = 8.0;
  const double cx = w / 2, cy = h / 2;
  static const char *const panel_names[] = {"LF", "RF", "LR", "RR"};
  cairo_text_extents_t ext;

  set_rgba(cr, rp->base.foreground_color, 1.0);
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE);
  cairo_text_extents(cr, panel_names[panel_number], &ext);
  double label_y = top ? cy - gap - ext.y_bearing - ext.height
                       : cy + gap - ext.y_bearing;
  draw_ink_aligned_text(cr, cx + (right ? gap : -gap), label_y,
                 panel_names[panel_number], !right);
  if (!sample->available)
    return;

  const char *units[] = {str_from_unit_enum(rp->pressure_units),
                         str_from_unit_enum(rp->temperature_units)};
  char values[2][80];
  snprintf(values[0], sizeof values[0], "%.0f", sample->pressure);
  snprintf(values[1], sizeof values[1], "%.0f", sample->temperature);

  set_rgba(cr, sample->color, 1.0);
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE - 15);
  double unit_width = 0;
  for (int i = 0; i < 2; i++) {
    cairo_text_extents(cr, units[i], &ext);
    if (ext.width > unit_width)
      unit_width = ext.width;
  }

  double font_size = DEFAULT_VALUE_FONT_SIZE - 40;
  set_digital_font(cr, font_size);
  double value_width = 0;
  for (int i = 0; i < 2; i++) {
    cairo_text_extents(cr, values[i], &ext);
    if (ext.width > value_width)
      value_width = ext.width;
  }
  double available = cx - 2 * margin - gap - unit_width;
  if (available <= 0)
    return;
  if (value_width > available) {
    cairo_set_font_size(cr, font_size * available / value_width);
    value_width = available;
  }
  double value_x = right ? w - margin - unit_width - gap - value_width
                         : margin;
  double unit_x = value_x + value_width + gap;
  double ascent = 0, descent = 0;
  for (int i = 0; i < 2; i++) {
    cairo_text_extents(cr, values[i], &ext);
    if (-ext.y_bearing > ascent) ascent = -ext.y_bearing;
    if (ext.y_bearing + ext.height > descent)
      descent = ext.y_bearing + ext.height;
  }
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE - 15);
  for (int i = 0; i < 2; i++) {
    cairo_text_extents(cr, units[i], &ext);
    if (-ext.y_bearing > ascent) ascent = -ext.y_bearing;
    if (ext.y_bearing + ext.height > descent)
      descent = ext.y_bearing + ext.height;
  }
  double pitch = ascent + descent + 5.0;
  double yy = top ? margin + ascent : h - margin - descent - pitch;
  for (int i = 0; i < 2; i++)
    draw_ink_aligned_text(cr, unit_x, yy + i * pitch, units[i], false);
  set_digital_font(cr, font_size);
  /* Restore the fitted font size after measuring the unit labels. */
  double measured = 0;
  for (int i = 0; i < 2; i++) {
    cairo_text_extents(cr, values[i], &ext);
    if (ext.width > measured) measured = ext.width;
  }
  if (measured > available)
    cairo_set_font_size(cr, font_size * available / measured);
  for (int i = 0; i < 2; i++)
    draw_ink_aligned_text(cr, value_x, yy + i * pitch, values[i], false);
}

void draw_tpms_panel(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                     gpointer user_data) {
  (void)area;
  TPMSPanel *rp = *(TPMSPanel **)user_data;
  assert(NULL != rp);


  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  /* Uniform font scaling, but use the full rectangular allocation. */
  double scale = (width < height ? width : height) / 300.0;
  double w = width / scale, h = height / scale;
  cairo_scale(cr, scale, scale);

  set_rgba(cr, rp->base.foreground_color, 1.0);
  cairo_set_line_width(cr, 2.0);
  cairo_move_to(cr, w / 2, 26);
  cairo_line_to(cr, w / 2, h - 26);
  cairo_move_to(cr, 26, h / 2);
  cairo_line_to(cr, w - 26, h / 2);
  cairo_stroke(cr);

  for (int i = 0; i < 4; i++)
    draw_tpms_sub_panel(cr, rp, i, i < 2, i % 2 != 0, w, h);

  cairo_stroke(cr);
  cairo_restore(cr);
}

static const struct PanelVTable tpms_vtable = {
    .draw = draw_tpms_panel,
    .update = tpms_update,
};

Panel *create_tpms_panel(void) {
  TPMSPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &tpms_vtable;
  lg->pressure_units = UNKNOWN_UNIT;
  lg->temperature_units = UNKNOWN_UNIT;
  return &lg->base;
}
