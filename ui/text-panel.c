#include "yaml-output.h"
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

void draw_text_panel (GtkDrawingArea* area,
				cairo_t* cr,
				int width,
				int height,
				gpointer user_data)
{
  (void) area;
  TextPanel* rp = *(TextPanel**) user_data;
  assert(NULL != rp);
  
  char buffer[80];
  double value;

  int foreground_color;
  int background_color;
  int register_state;
  
  register_state = register_read(rp -> base.data_register_ids[0], &value);
  value = convert_units(value, rp -> units);

  switch (register_state) {
  case VALID:
      foreground_color = get_fg_color ((Panel*)rp, value);
      break;

  case STALE:
      /* see if this works out */
      return;

  case TIMEOUT:
      foreground_color = rp -> base.timeout_warn_color;
      break;
  }

  background_color = rp -> base.background_color;
  set_rgba(cr, background_color, 1.0);
  cairo_paint (cr);
  
  if (0 != rp -> base.border) {
    cairo_set_line_width (cr, 1.0);
    set_rgba (cr, rp -> base.foreground_color, 1.0);
    rounded_rectangle (cr, 5.0, 5.0, height - 10, width - 10, 5.0);
    cairo_stroke (cr);
  }

  /*
   * Draw labels and current value
   */
  cairo_select_font_face (
			  cr,
			  "Orbitron",
			  CAIRO_FONT_SLANT_NORMAL,
			  CAIRO_FONT_WEIGHT_NORMAL
			  );

  cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE);
  set_rgba (cr, foreground_color, 1.0);

  cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE - 4);
  sprintf (buffer, "%s", str_from_unit_enum (rp -> units));
  show_text_left_justified (cr, 238 + XOFFSET + 40, 65 + YOFFSET, buffer);
  cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE);

  // Print Label
  if ('\0' != rp -> label[0]) {
    sprintf (buffer, "%s", rp -> label);
    show_text_unjustified (cr, 20 + XOFFSET, 10 + YOFFSET, buffer);
    cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE);
  }
    
  // Print value field and burn-in 

  cairo_select_font_face (
			  cr,
			  "DSEG7Classic",
			  CAIRO_FONT_SLANT_ITALIC,
			  CAIRO_FONT_WEIGHT_NORMAL
			  );

  cairo_set_font_size (cr, DEFAULT_VALUE_FONT_SIZE + 20);
  sprintf (buffer, rp -> output_format, value);
    
  if (3 < strlen (buffer)) {
    show_text_right_justified (cr, width / 2.0 - 20, 180 + YOFFSET, buffer, 4);
    set_rgba (cr, foreground_color, 0.14);
//    show_text_burn_in (cr, width / 2.0, 160 + YOFFSET, buffer, 4);
//    set_rgba (cr, foreground_color, 1.0);
//    show_text_box (cr, width / 2.0, 160 + YOFFSET, buffer, 4);
  } else {
    show_text_right_justified (cr, width / 2.0 - 20, 180 + YOFFSET, buffer, 3);
    set_rgba (cr, foreground_color, 0.14);
    //  show_text_burn_in (cr, width / 2.0, 160 + YOFFSET, buffer, 3);
//    set_rgba (cr, foreground_color, 1.0);
//    show_text_box (cr, width / 2.0, 160 + YOFFSET, buffer, 3);
  }
}

void print_text_panel (FILE* fp, const Panel* g) {
  const TextPanel* rp = (const TextPanel*) g;

  yaml_print_string(fp, "    label", rp->label);
  yaml_print_string(fp, "    output_format", rp->output_format);
  fprintf (fp, "    units: \"%s\"\n", str_from_unit_enum (rp -> units));

}

static bool text_set_parameter (Panel* p, const char* key, const char* value) {
  TextPanel* lg = (TextPanel*) p;
  if (strcmp(key, "label") == 0) {
    snprintf(lg->label, sizeof lg->label, "%s", value);
    return true;
  }
  if (strcmp(key, "output_format") == 0) {
    snprintf(lg->output_format, sizeof lg->output_format, "%s", value);
    return true;
  }
  if (strcmp(key, "units") == 0) {
    lg->units = enum_from_unit_str(value);
    return true;
  }
  return false;
}


static const struct PanelVTable text_vtable = {
  .set_parameter = text_set_parameter,
  .draw = draw_text_panel,
  .print = (void (*) (FILE*, const Panel*)) print_text_panel,
};

Panel* create_text_panel (void) {
  TextPanel* lg = calloc(1, sizeof *lg);
  if (!lg) return NULL;
  lg->base.vtable = &text_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
