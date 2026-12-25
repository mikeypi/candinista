#include <math.h>
#include "tpms-render.h"
#include "theme.h"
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
    double values[4];
    unsigned int ids[4] = {p->data_register_ids[start], p->data_register_ids[start+1], p->data_register_ids[start+2], RLAST};
    if (p->data_register_id_count > 12+i) ids[3] = p->data_register_ids[12+i];
    bool has_leak = ids[3] < RLAST;
    guint64 revision;
    register_state state = register_read_group_partial(ids, has_leak ? 4 : 3, values, &revision);
    if (!panel_revision_changed(&rp->groups[i], revision, state))
      continue;
    changed = true;
    sample->available = false;
    sample->color_role = COLOR_UNAVAILABLE;
    sample->state = state;
    sample->leak_available = false;
    if (state == STALE)
      continue;
    sample->leak_available = has_leak && state != TIMEOUT && isfinite(values[3]);
    sample->pressure = convert_units(values[0], rp->pressure_units);
    sample->temperature = convert_units(values[1], rp->temperature_units);
    sample->battery_voltage = values[2];
    if (has_leak) sample->leak = values[3];
    sample->state = state == TIMEOUT ? TIMEOUT : VALID;
    /* Pressure is calibrated in bar; classify before display-unit conversion. */
    sample->color_role = panel_value_role(p, values[0], sample->state);
    sample->available = true;
  }
  return changed;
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
  theme_get(rp->base.theme)->draw_tpms(cr, rp, w, h);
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
