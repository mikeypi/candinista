#include "yaml-output.h"
#define XOFFSET 0
#define YOFFSET 40

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <gtk/gtk.h>
#include <math.h>
#include <assert.h>

#include "units.h"
#include "panel.h"
#include "cairo-misc.h"
#include "panel_specs.h"

void draw_linear_gauge_panel (GtkDrawingArea* area,
				cairo_t* cr,
				int width,
				int height,
				gpointer user_data)
{
  (void) area;
  LinearPanel* rp = *(LinearPanel**) user_data;
  assert (NULL != rp);

  char buffer[80];
  int i;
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
  
  set_rgba (cr, background_color, 1.0);
  cairo_paint (cr);
  
  if (0 != rp -> base.border) {
    cairo_set_line_width (cr, 1.0);
    set_rgba (cr, rp -> base.foreground_color, 1.0);
    rounded_rectangle (cr, 5.0, 5.0, height - 10, width - 10, 5.0);
    cairo_stroke (cr);
  }

  cairo_set_line_width (cr, 2.0);
  set_rgba (cr, foreground_color, 1.0);

  for (i = 0; i < rp -> bargraph_segment_count; i++) {
    if (value >  rp -> bargraph_segments[i].max) {

      set_rgba (cr, foreground_color, 1.0);
      cairo_rectangle (cr,
		       rp -> bargraph_segments[i].start_x + 2,
		       rp -> bargraph_segments[i].start_y + 2,
		       rp -> bargraph_segments[i].width - 4,
		       rp -> bargraph_segments[i].height - 4);
      cairo_fill (cr);
    }

    cairo_rectangle (cr,
		     rp -> bargraph_segments[i].start_x,
		     rp -> bargraph_segments[i].start_y,
		     rp -> bargraph_segments[i].width,
		     rp -> bargraph_segments[i].height);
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
  show_text_left_justified (cr, 238 + XOFFSET + 40, 85 + YOFFSET, buffer);
  cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE);

  // Print Label
  if ('\0' != rp -> label[0]) {
    sprintf (buffer, "%s", rp -> label);
    show_text_unjustified (cr, 70 + XOFFSET, 210 + YOFFSET, buffer);
    cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE);
  }
    
  // Print value field and burn-in 
  cairo_select_font_face (
			  cr,
			  "DSEG7Classic",
			  CAIRO_FONT_SLANT_ITALIC,
			  CAIRO_FONT_WEIGHT_NORMAL
			  );

  cairo_set_font_size (cr, DEFAULT_VALUE_FONT_SIZE);
  sprintf (buffer, rp -> output_format, value);
    
  if (3 < strlen (buffer)) {
    show_text_right_justified (cr, width / 2.0, 160 + YOFFSET, buffer, 4);
    set_rgba (cr, foreground_color, 0.14);
    show_text_burn_in (cr, width / 2.0, 160 + YOFFSET, buffer, 4);
    set_rgba (cr, foreground_color, 1.0);
    show_text_box (cr, width / 2.0, 160 + YOFFSET, buffer, 4);
  } else {
    show_text_right_justified (cr, width / 2.0, 160 + YOFFSET, buffer, 3);
    set_rgba (cr, foreground_color, 0.14);
    show_text_burn_in (cr, width / 2.0, 160 + YOFFSET, buffer, 3);
    set_rgba (cr, foreground_color, 1.0);
    show_text_box (cr, width / 2.0, 160 + YOFFSET, buffer, 3);
  }
}

void print_linear_panel (FILE* fp, const Panel* g) {
  const LinearPanel* rp = (const LinearPanel*) g;

  yaml_print_string(fp, "    label", rp -> label);
  fprintf (fp, "    min_value: %.17g\n", rp -> min);
  fprintf (fp, "    max_value: %.17g\n", rp -> max);
  yaml_print_string(fp, "    output_format", rp -> output_format);
  fprintf (fp, "    units: \"%s\"\n", str_from_unit_enum (rp -> units));

}

static bool linear_set_parameter (Panel* p, const char* key, const char* value) {
  LinearPanel* lg = (LinearPanel*) p;
  if (strcmp(key, "label") == 0) {
    snprintf(lg -> label, sizeof lg -> label, "%s", value);
    return true;
  }
  if (strcmp(key, "output_format") == 0) {
    snprintf(lg -> output_format, sizeof lg -> output_format, "%s", value);
    return true;
  }
  if (strcmp(key, "min_value") == 0) {
    lg -> min = atof(value);
    return true;
  }
  if (strcmp(key, "max_value") == 0) {
    lg -> max = atof(value);
    return true;
  }
  if (strcmp(key, "units") == 0) {
    lg -> units = enum_from_unit_str(value);
    return true;
  }
  return false;
}

static void linear_finalize (Panel* p) {
  LinearPanel* lg = (LinearPanel*) p;
  if ((0 == lg -> max) && (0 == lg -> min)) {
    fprintf (stderr, "error: max and min not specified for linear gauge\n");
  }

  if (lg -> min > lg -> max) {
    fprintf (stderr, "error: min greater than max for linear gauge\n");
  }
  
  lg -> bargraph_origin_x = DEFAULT_BARGRAPH_ORIGIN_X;
  lg -> bargraph_origin_y = DEFAULT_BARGRAPH_ORIGIN_Y;
  lg -> bargraph_width = DEFAULT_BARGRAPH_WIDTH;
  lg -> bargraph_height = DEFAULT_BARGRAPH_HEIGHT;
  lg -> bargraph_segment_count = DEFAULT_BARGRPAH_SEGMENT_COUNT;

  lg -> bargraph_segments = (bargraph_segment*) calloc (lg -> bargraph_segment_count, sizeof (bargraph_segment));

  double delta_x = lg -> bargraph_width  / lg -> bargraph_segment_count;
  double total_x =  lg -> bargraph_origin_x;
  double y;

  for (int i = 0; i < lg -> bargraph_segment_count; i++) {
    lg -> bargraph_segments[i].width = delta_x; 
    lg -> bargraph_segments[i].start_x = total_x;
    lg -> bargraph_segments[i].start_y = lg -> bargraph_origin_y;
    y = sqrt (pow (total_x / lg -> bargraph_width, 2) + 1) - 1;
    lg -> bargraph_segments[i].height = (y + 0.1) * lg -> bargraph_height;
    lg -> bargraph_segments[i].max =
      (lg -> max - lg -> min) * ((double) i / (double) lg -> bargraph_segment_count) + lg -> min;
    total_x += delta_x;

  }
}

static const struct PanelVTable linear_vtable = {
  .set_parameter = linear_set_parameter,
  .finalize = linear_finalize,
  .draw = draw_linear_gauge_panel,
  .print = (void (*) (FILE*, const Panel*)) print_linear_panel,
};

Panel* create_linear_gauge_panel (void) {
  LinearPanel* lg = calloc(1, sizeof *lg);
  if (!lg) return NULL;
  lg -> base.vtable = &linear_vtable;
  lg -> units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg -> base;
}
