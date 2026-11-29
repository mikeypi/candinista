#include <stdio.h>
#include <gtk/gtk.h>

#include "units.h"
#include "candinista.h"
#include "panel.h"

char*
string_from_panel_type_enum (const panel_type t) {
  switch (t) {
  case RADIAL_PRESSURE_PANEL: return ("radial_pressure");
  case RADIAL_TEMPERATURE_PANEL: return ("radial_temperature");
  case LINEAR_PRESSURE_PANEL: return ("linear_pressure");
  case LINEAR_TEMPERATURE_PANEL: return ("linear_temperature");
  case INFO_PANEL: return ("info");
  case TPMS_PANEL: return ("tpms");
  case GPS_PANEL: return ("gps");
  case UNKNOWN_PANEL: 
  default: return ("unknown panel type");
  }
}

static void print_int_array (FILE* fp, const char* label,
                               unsigned int* v,
                               size_t count)
{
  fprintf (fp, "%s: [", label);
  for (size_t i = 0; i < count; i++) {
    fprintf (fp, "%d", v[i]);
    if (i + 1 < count)
      fprintf (fp, ", ");
  }

  fprintf (fp, "]\n");
}

void panel_print (FILE* fp, const Panel* g) {
  fprintf (fp, "  - type: %s\n",
	   string_from_panel_type_enum (g -> type));

  fprintf (fp, "    row_index: %d\n", g -> row_index);
  fprintf (fp, "    column_index: %d\n", g -> column_index);
  fprintf (fp, "    layer_index: %d\n", g -> layer_index);

  if (0 != g -> border) {
    fprintf (fp, "    border: %d\n", g -> border);
  }

  if (DEFAULT_FOREGROUND_RGB != g -> foreground_color) {
    fprintf (fp, "    foreground_color: 0x%x\n", g -> foreground_color);
  }

  if (DEFAULT_BACKGROUND_RGB != g -> background_color) {
    fprintf (fp, "    background_color: 0x%x\n", g -> background_color);
  }
  
  if (DEFAULT_HIGH_WARN_RGB != g -> high_warn_color) {
    fprintf (fp, "    high_warn_color: 0x%x\n", g -> high_warn_color);
  }
  
  if (DEFAULT_LOW_WARN_RGB != g -> low_warn_color) {
    fprintf (fp, "    low_warn_color: 0x%x\n", g -> low_warn_color);
  }
  
  if (0 != g -> timeout) {
    fprintf (fp, "    timeout: %d\n", g -> timeout);
  }

  g -> vtable -> print(fp, g);

  print_int_array (fp, "    register indicies", (unsigned int *)g -> data_register_ids, g -> data_register_id_count);
}      

void panel_init_base (Panel* p, Panel* lg) {

  memcpy (lg, p, sizeof (Panel));

  sprintf(lg -> name, "%s-%d-%d-%d", string_from_panel_type_enum(lg -> type),
          lg -> column_index, lg -> row_index, lg -> layer_index);
}

int
get_fg_color (const Panel *g, const double value) {
  if ((g -> high_warn == g -> low_warn) || (isnan (value))) {
    return (g -> foreground_color);
  }

  if (value > g -> high_warn) {
    return (g -> high_warn_color);
  }

  if (value < g -> low_warn) {
    return (g -> low_warn_color);
  }

  return (g -> foreground_color);
}
