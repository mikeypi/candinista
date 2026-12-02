#define XOFFSET 0
#define YOFFSET 40

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <gtk/gtk.h>
#include <time.h>
#include <sys/sysinfo.h>
#include <assert.h>

#include "units.h"
#include "panel.h"
#include "cairo-misc.h"
#include "panel_specs.h"

void draw_info_panel (GtkDrawingArea* area,
				cairo_t* cr,
				int width,
				int height,
				gpointer user_data)
{
  (void) area;
  (void) width;
  (void) height;
  InfoPanel* rp = *(InfoPanel**) user_data;
  assert (NULL != rp);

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
  set_rgba (cr, background_color, 1.0);
  
  /*
   * Draw labels and current value
   */
  cairo_select_font_face (
			  cr,
			  "Orbitron",
			  CAIRO_FONT_SLANT_NORMAL,
			  CAIRO_FONT_WEIGHT_NORMAL
			  );

  cairo_set_font_size (cr, DEFAULT_LABEL_FONT_SIZE - 12);
  set_rgba (cr, foreground_color, 1.0);

  time_t timer = time (NULL);
  sprintf (buffer, "%s", ctime (&timer));
  /* the string returned by ctime ends with a newline. This fixes that. */
  buffer [strlen (buffer) - 1] = '\0';
  show_text_unjustified (cr, 20 + XOFFSET, 5 + YOFFSET, buffer);


  FILE *f = fopen ("/proc/loadavg", "r");
  double a, b, c;

  if (f && fscanf (f, "%lf %lf %lf", &a, &b, &c) == 3) {
    sprintf ( buffer, "Load avg: %.2f %.2f %.2f", a, b, c);
    fclose (f);
  }

  show_text_unjustified (cr, 20 + XOFFSET, 28 + YOFFSET, buffer);

  f = fopen ("/sys/class/thermal/thermal_zone0/temp", "r");
  int temp;
  fscanf (f, "%d", &temp);
  fclose (f);

  sprintf (buffer, "CPU temp: %.1f°C", temp / 1000.0);
  show_text_unjustified (cr, 20 + XOFFSET, 51 + YOFFSET, buffer);
}

void print_info_panel (FILE* fp, const Panel* g) {
  const InfoPanel* p = (const InfoPanel*)g;
  fprintf(fp, "    units: \"%s\"\n", str_from_unit_enum(p->units));
}

static bool info_set_parameter (Panel* p, const char* key, const char* value) {
  InfoPanel* lg = (InfoPanel*) p;
  if (strcmp(key, "units") == 0) {
    lg->units = enum_from_unit_str(value);
    return true;
  }
  return false;
}

static const struct PanelVTable info_vtable = {
  .set_parameter = info_set_parameter,
  .draw = draw_info_panel,
  .print = (void (*) (FILE*, const Panel*)) print_info_panel,
};

Panel* create_info_panel (void) {
  InfoPanel* lg = calloc(1, sizeof *lg);
  if (!lg) return NULL;
  lg->base.vtable = &info_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
