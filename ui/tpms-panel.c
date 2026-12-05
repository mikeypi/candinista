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
  const double qw = w / 2, qh = h / 2;
  const double cx = (right ? 1.5 : 0.5) * qw;
  const double cy = (top ? 0.5 : 1.5) * qh;
  const double margin = 12.0, gap = 8.0, label_gap = 18.0;
  const int tire_label_size = DEFAULT_LABEL_FONT_SIZE * 85 / 100;
  static const char *const panel_names[] = {"LF", "RF", "LR", "RR"};
  const char *label = panel_names[panel_number];
  cairo_text_extents_t ext;

  if (!sample->available) {
    set_rgba(cr, rp->base.foreground_color, 1.0);
    set_label_font(cr, tire_label_size);
    cairo_text_extents(cr, label, &ext);
    draw_ink_aligned_text(cr, cx - ext.width / 2,
                          cy - ext.y_bearing - ext.height / 2, label, false);
    return;
  }

  const char *units[] = {str_from_unit_enum(rp->pressure_units),
                         str_from_unit_enum(rp->temperature_units)};
  char values[2][80];
  snprintf(values[0], sizeof values[0], "%.0f", sample->pressure);
  snprintf(values[1], sizeof values[1], "%.0f", sample->temperature);

  /* Measure the entire group at nominal size, then fit it uniformly. */
  double label_width, label_height, label_bearing;
  double max_label_width = 0, max_label_height = 0;
  double value_width = 0, unit_width = 0, ascent = 0, descent = 0;
  set_label_font(cr, tire_label_size);
  cairo_text_extents(cr, label, &ext);
  label_width = ext.width;
  label_height = ext.height;
  label_bearing = ext.y_bearing;
  for (int i = 0; i < 4; i++) {
    cairo_text_extents(cr, panel_names[i], &ext);
    if (ext.width > max_label_width) max_label_width = ext.width;
    if (ext.height > max_label_height) max_label_height = ext.height;
  }
  set_digital_font(cr, DEFAULT_VALUE_FONT_SIZE - 40);
  for (int i = 0; i < 2; i++) {
    cairo_text_extents(cr, values[i], &ext);
    if (ext.width > value_width) value_width = ext.width;
    if (-ext.y_bearing > ascent) ascent = -ext.y_bearing;
    if (ext.y_bearing + ext.height > descent)
      descent = ext.y_bearing + ext.height;
  }
  /* Use the widest reading across all available tires for a common fit. */
  for (int tire = 0; tire < 4; tire++) {
    if (!rp->samples[tire].available) continue;
    char reading[80];
    for (int i = 0; i < 2; i++) {
      snprintf(reading, sizeof reading, "%.0f", i == 0 ?
               rp->samples[tire].pressure : rp->samples[tire].temperature);
      cairo_text_extents(cr, reading, &ext);
      if (ext.width > value_width) value_width = ext.width;
      if (-ext.y_bearing > ascent) ascent = -ext.y_bearing;
      if (ext.y_bearing + ext.height > descent)
        descent = ext.y_bearing + ext.height;
    }
  }
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE - 15);
  for (int i = 0; i < 2; i++) {
    cairo_text_extents(cr, units[i], &ext);
    if (ext.width > unit_width) unit_width = ext.width;
    if (-ext.y_bearing > ascent) ascent = -ext.y_bearing;
    if (ext.y_bearing + ext.height > descent)
      descent = ext.y_bearing + ext.height;
  }
  const double reading_width = value_width + gap + unit_width;
  const double group_width = reading_width > max_label_width ? reading_width : max_label_width;
  const double pitch = ascent + descent + gap;
  const double group_height = max_label_height + label_gap + pitch + ascent + descent;
  double fit = (qw - 2 * margin) / group_width;
  double vertical_fit = (qh - 2 * margin) / group_height;
  if (vertical_fit < fit) fit = vertical_fit;
  if (fit <= 0) return;
  /* Avoid excessively large type in unusually elongated quadrants. */
  if (fit > 1.35) fit = 1.35;

  cairo_save(cr);
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, fit, fit);
  /* Use spare vertical space to separate the label from the readings.
   * Work in nominal coordinates after accounting for the fitted scale. */
  const double spare_height = (qh - 2 * margin) / fit - group_height;
  const double extra_gap = spare_height > 0 ? spare_height * 0.25 : 0;
  const double y = -(group_height + extra_gap) / 2;
  const double value_x = -reading_width / 2 + value_width;
  const double unit_x = value_x + gap;
  const double baseline = y + max_label_height + label_gap + extra_gap + ascent;

  set_rgba(cr, rp->base.foreground_color, 1.0);
  set_label_font(cr, tire_label_size);
  draw_ink_aligned_text(cr, -label_width / 2, y + (max_label_height - label_height) / 2 - label_bearing, label, false);
  set_rgba(cr, sample->color, 1.0);
  set_digital_font(cr, DEFAULT_VALUE_FONT_SIZE - 40);
  for (int i = 0; i < 2; i++)
    draw_ink_aligned_text(cr, value_x, baseline + i * pitch, values[i], true);
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE - 15);
  for (int i = 0; i < 2; i++)
    draw_ink_aligned_text(cr, unit_x, baseline + i * pitch, units[i], false);
  cairo_restore(cr);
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
  cairo_move_to(cr, w / 2, h * 0.12);
  cairo_line_to(cr, w / 2, h * 0.88);
  cairo_move_to(cr, w * 0.12, h / 2);
  cairo_line_to(cr, w * 0.88, h / 2);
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
