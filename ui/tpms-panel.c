#define XOFFSET 0
#define YOFFSET 40

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <gtk/gtk.h>
#include <assert.h>

#include "units.h"
#include "panel.h"
#include "cairo-misc.h"
#include "panel_specs.h"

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
                         int pressure_register,
                         int temperature_register,
                         int battery_voltage_register,
                         int panel_number,
                         bool top,
                         bool right) {
    double xx;
    double yy;
    char abuf[80];
    char bbuf[80];

    double pressure;
    double temperature;
    double battery_voltage;

    int foreground_color;
    int register_state;

    register_state = register_read(rp -> base.data_register_ids[pressure_register], &pressure);
    pressure = convert_units(pressure, rp -> pressure_units);

    switch (register_state) {
    case VALID:
        foreground_color = get_fg_color ((Panel*)rp, pressure);
        break;

    case STALE:
        /* see if this works out */
        return;

    case TIMEOUT:
        foreground_color = rp -> base.timeout_warn_color;
        break;
    }

    /* The haltech tpms returns pressure, temperature and voltage as a triplet. So
       only checking the voltage for stalenss may be workable */
    
    register_state = register_read(rp -> base.data_register_ids[temperature_register], &temperature);
    temperature = convert_units(temperature, rp -> temperature_units);

    register_state = register_read(rp -> base.data_register_ids[battery_voltage_register], &battery_voltage);

    set_rgba (cr, foreground_color, 1.0);

    cairo_select_font_face (cr, "DSEG7Classic", CAIRO_FONT_SLANT_ITALIC, CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size (cr, DEFAULT_VALUE_FONT_SIZE - 40);
    cairo_set_line_width (cr, 1.0);

    /* Print Pressure and Temperature */

    sprintf(abuf, "%.0f", pressure);
    sprintf(bbuf, "%.0f", temperature);
  
    int ax = strlen (abuf);
    int bx = strlen (bbuf);
    if (bx > ax) ax = bx;

    yy = (top) ? y + 35 : y + 100;
    
    if (right) {
        show_text_right_justified (cr, x + 80, yy, abuf, 3);
        show_text_right_justified (cr, x + 80, yy + 32, bbuf, 3);
    } else {
        show_text_right_justified (cr, x + ((ax - 1) * 18), yy, abuf, 3);
        show_text_right_justified (cr, x + ((ax - 1) * 18), yy + 32, bbuf, 3);
    }

    /* Print unit labels */
    cairo_select_font_face (cr,
                            "Orbitron",
                            CAIRO_FONT_SLANT_NORMAL,
                            CAIRO_FONT_WEIGHT_NORMAL);

    cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE - 15);

    yy = (top) ? y + 35 : y + 100;
    xx = (right) ? x + 95 :  x + 45 + ((ax - 1) * 18);

    sprintf (abuf, "%s", str_from_unit_enum (rp -> pressure_units));
    sprintf (bbuf, "%s", str_from_unit_enum (rp -> temperature_units));
  
    if (right) {
        show_text_right_justified (cr, 34 + xx, yy, abuf, 3); 
        show_text_right_justified (cr, 34 + xx, yy + 32, bbuf, 3); 
    } else {
        show_text_unjustified (cr, xx, yy, abuf);
        show_text_unjustified (cr, xx, yy + 32, bbuf);
    }

    /* Print panel label */
    yy = (top) ? y + 135 : y + 30;
    xx = (right) ? x + 7 : x + 105;

    cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE);
    char* panel_names[] = {"LF", "RF", "LR", "RR"};
    show_text_unjustified (cr, xx, yy, panel_names[panel_number]);
}

 
void draw_tpms_panel (GtkDrawingArea* area,
		      cairo_t* cr,
		      int width,
		      int height,
		      gpointer user_data)
{
    (void) area;
    TPMSPanel* rp = *(TPMSPanel**) user_data;  
    assert (NULL != rp);

    int background_color = rp -> base.background_color;
  
    double x;
    double y;

    set_rgba (cr, background_color, 1.0);
    cairo_paint (cr);

    if (0 != rp -> base.border) {
        cairo_set_line_width (cr, 1.0);
        set_rgba (cr, rp -> base.foreground_color, 1.0);
        rounded_rectangle (cr, 5.0, 5.0, height - 10, width - 10, 5.0);
        cairo_stroke (cr);
    }

    set_rgba (cr, rp -> base.foreground_color, 1.0);
    cairo_set_line_width (cr, 2.0);
    cairo_move_to (cr, (double) width / 2, 30);
    cairo_line_to (cr, (double) width / 2, height - 30);
    
    cairo_move_to (cr, 30, (double) height / 2);
    cairo_line_to (cr, width - 30, (double) height / 2);
    cairo_stroke (cr);

    set_rgba (cr, rp -> base.foreground_color, 1.0);

    x = 5.0; y = 5.0;
    draw_tpms_sub_panel(cr, rp, x, y,
                        HALTECH_TPMS_PRESSURE_FRONT_LEFT_REGISTER,
                        HALTECH_TPMS_TEMPERATURE_FRONT_LEFT_REGISTER,
                        HALTECH_TPMS_BATTERY_VOLTAGE_FRONT_LEFT_REGISTER,
                        0,
                        true, false);


    x = width / 2.0 + 5.0; y = 5.0;
    draw_tpms_sub_panel(cr, rp, x, y,
                        HALTECH_TPMS_PRESSURE_FRONT_RIGHT_REGISTER,
                        HALTECH_TPMS_TEMPERATURE_FRONT_RIGHT_REGISTER,
                        HALTECH_TPMS_BATTERY_VOLTAGE_FRONT_RIGHT_REGISTER,
                        1,
                        true, true); 
 

    x = 5.0; y = height / 2.0 + 5.0;
    draw_tpms_sub_panel(cr, rp, x, y,
                        HALTECH_TPMS_PRESSURE_REAR_LEFT_REGISTER,
                        HALTECH_TPMS_TEMPERATURE_REAR_LEFT_REGISTER,
                        HALTECH_TPMS_BATTERY_VOLTAGE_REAR_LEFT_REGISTER,
                        2,
                        false, false);
  
    x = width / 2.0 + 5.0; y = height / 2.0 + 5.0;
    draw_tpms_sub_panel(cr, rp, x, y,
                        HALTECH_TPMS_PRESSURE_REAR_RIGHT_REGISTER,
                        HALTECH_TPMS_TEMPERATURE_REAR_RIGHT_REGISTER,
                        HALTECH_TPMS_BATTERY_VOLTAGE_REAR_RIGHT_REGISTER,
                        3,
                        false, true);
  
    cairo_stroke (cr);
}


void print_tpms_panel(FILE *fp, const Panel *g) {
    TPMSPanel* tp = (TPMSPanel*) g;
    fprintf(fp, "    pressure_units: \"%s\"\n",
            str_from_unit_enum(tp -> pressure_units));
    fprintf(fp, "    temperature_units: \"%s\"\n",
            str_from_unit_enum(tp -> temperature_units));
}

static bool tpms_set_parameter (Panel* p, const char* key, const char* value) {
  TPMSPanel* lg = (TPMSPanel*) p;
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
    .print = (void (*) (FILE* fp, const Panel*)) print_tpms_panel,
};

Panel* create_tpms_panel (void) {
  TPMSPanel* lg = calloc(1, sizeof *lg);
  if (!lg) return NULL;
  lg->base.vtable = &linear_vtable;
  lg->pressure_units = UNKNOWN_UNIT;
  lg->temperature_units = UNKNOWN_UNIT;
  return &lg->base;
}
