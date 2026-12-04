#define XOFFSET 0
#define YOFFSET 40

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

void draw_tpms_sub_panel(cairo_t *cr, TPMSPanel *rp, double x, double y,
                         int pressure_register, int temperature_register,
                         int battery_voltage_register, int panel_number,
                         bool top, bool right) {
  double xx;
  double yy;
  char abuf[80];
  char bbuf[80];

  if (rp->base.data_register_id_count <= (unsigned int)battery_voltage_register)
    return;

  unsigned int ids[] = {rp->base.data_register_ids[pressure_register],
                        rp->base.data_register_ids[temperature_register],
                        rp->base.data_register_ids[battery_voltage_register]};
  double values[3];
  register_state state = register_read_group(ids, 3, values);
  if (state == STALE)
    return;

  double pressure = convert_units(values[0], rp->pressure_units);
  double temperature = convert_units(values[1], rp->temperature_units);
  int foreground_color = state == TIMEOUT ? rp->base.timeout_warn_color
                                          : get_fg_color(&rp->base, pressure);

  set_rgba(cr, foreground_color, 1.0);

  set_digital_font(cr, DEFAULT_VALUE_FONT_SIZE - 40);
  cairo_set_line_width(cr, 1.0);

  /* Print Pressure and Temperature */

  sprintf(abuf, "%.0f", pressure);
  sprintf(bbuf, "%.0f", temperature);

  int ax = strlen(abuf);
  int bx = strlen(bbuf);
  if (bx > ax)
    ax = bx;

  yy = (top) ? y + 35 : y + 100;

  if (right) {
    draw_numeric_field(cr, (int)(x + 80), (int)(yy), abuf, 3);
    draw_numeric_field(cr, (int)(x + 80), (int)(yy + 32), bbuf, 3);
  } else {
    draw_numeric_field(cr, (int)(x + ((ax - 1) * 18)), (int)(yy), abuf, 3);
    draw_numeric_field(cr, (int)(x + ((ax - 1) * 18)), (int)(yy + 32), bbuf, 3);
  }

  /* Print unit labels */
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE - 15);

  yy = (top) ? y + 35 : y + 100;
  xx = (right) ? x + 95 : x + 45 + ((ax - 1) * 18);

  sprintf(abuf, "%s", str_from_unit_enum(rp->pressure_units));
  sprintf(bbuf, "%s", str_from_unit_enum(rp->temperature_units));

  if (right) {
    draw_numeric_field(cr, (int)(34 + xx), (int)(yy), abuf, 3);
    draw_numeric_field(cr, (int)(34 + xx), (int)(yy + 32), bbuf, 3);
  } else {
    draw_text(cr, (int)(xx), (int)(yy), abuf, TEXT_LEFT);
    draw_text(cr, (int)(xx), (int)(yy + 32), bbuf, TEXT_LEFT);
  }

  /* Print panel label */
  yy = (top) ? y + 135 : y + 30;
  xx = (right) ? x + 7 : x + 105;

  cairo_set_font_size(cr, DEFAULT_LABEL_FONT_SIZE);
  char *panel_names[] = {"LF", "RF", "LR", "RR"};
  draw_text(cr, (int)(xx), (int)(yy), panel_names[panel_number], TEXT_LEFT);
}

void draw_tpms_panel(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                     gpointer user_data) {
  (void)area;
  TPMSPanel *rp = *(TPMSPanel **)user_data;
  assert(NULL != rp);


  double x;
  double y;

  draw_panel_background(cr, &rp->base, width, height);
  draw_panel_border(cr, &rp->base, width, height);

  set_rgba(cr, rp->base.foreground_color, 1.0);
  cairo_set_line_width(cr, 2.0);
  cairo_move_to(cr, (double)width / 2, 30);
  cairo_line_to(cr, (double)width / 2, height - 30);

  cairo_move_to(cr, 30, (double)height / 2);
  cairo_line_to(cr, width - 30, (double)height / 2);
  cairo_stroke(cr);

  set_rgba(cr, rp->base.foreground_color, 1.0);

  x = 5.0;
  y = 5.0;
  draw_tpms_sub_panel(cr, rp, x, y, HALTECH_TPMS_PRESSURE_FRONT_LEFT_REGISTER,
                      HALTECH_TPMS_TEMPERATURE_FRONT_LEFT_REGISTER,
                      HALTECH_TPMS_BATTERY_VOLTAGE_FRONT_LEFT_REGISTER, 0, true,
                      false);

  x = width / 2.0 + 5.0;
  y = 5.0;
  draw_tpms_sub_panel(cr, rp, x, y, HALTECH_TPMS_PRESSURE_FRONT_RIGHT_REGISTER,
                      HALTECH_TPMS_TEMPERATURE_FRONT_RIGHT_REGISTER,
                      HALTECH_TPMS_BATTERY_VOLTAGE_FRONT_RIGHT_REGISTER, 1,
                      true, true);

  x = 5.0;
  y = height / 2.0 + 5.0;
  draw_tpms_sub_panel(cr, rp, x, y, HALTECH_TPMS_PRESSURE_REAR_LEFT_REGISTER,
                      HALTECH_TPMS_TEMPERATURE_REAR_LEFT_REGISTER,
                      HALTECH_TPMS_BATTERY_VOLTAGE_REAR_LEFT_REGISTER, 2, false,
                      false);

  x = width / 2.0 + 5.0;
  y = height / 2.0 + 5.0;
  draw_tpms_sub_panel(cr, rp, x, y, HALTECH_TPMS_PRESSURE_REAR_RIGHT_REGISTER,
                      HALTECH_TPMS_TEMPERATURE_REAR_RIGHT_REGISTER,
                      HALTECH_TPMS_BATTERY_VOLTAGE_REAR_RIGHT_REGISTER, 3,
                      false, true);

  cairo_stroke(cr);
}

void print_tpms_panel(FILE *fp, const Panel *g) {
  TPMSPanel *tp = (TPMSPanel *)g;
  fprintf(fp, "    pressure_units: \"%s\"\n",
          str_from_unit_enum(tp->pressure_units));
  fprintf(fp, "    temperature_units: \"%s\"\n",
          str_from_unit_enum(tp->temperature_units));
}

static bool tpms_set_parameter(Panel *p, const char *key, const char *value) {
  TPMSPanel *lg = (TPMSPanel *)p;
  if (strcmp(key, "pressure_units") == 0) {
    lg->pressure_units = enum_from_unit_str(value);
    return true;
  }
  if (strcmp(key, "temperature_units") == 0) {
    lg->temperature_units = enum_from_unit_str(value);
    return true;
  }
  return false;
}

static const struct PanelVTable linear_vtable = {
    .set_parameter = tpms_set_parameter,
    .draw = draw_tpms_panel,
    .print = (void (*)(FILE *fp, const Panel *))print_tpms_panel,
};

Panel *create_tpms_panel(void) {
  TPMSPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &linear_vtable;
  lg->pressure_units = UNKNOWN_UNIT;
  lg->temperature_units = UNKNOWN_UNIT;
  return &lg->base;
}
