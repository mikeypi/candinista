#include "yaml-output.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gtk/gtk.h>
#include <math.h>

#include "units.h"
#include "registers.h"
#include "sensor.h"

void sensor_destroy (Sensor* s) {
  fprintf (stderr, "freeing %s\n", s -> name);
  free (s -> name);
  free (s -> x_values);
  free (s -> y_values);
  free (s);
}

static void print_double_array (FILE* fp, const char* label,
                               const double *v,
                               size_t count)
{
  fprintf (fp, "%s: [", label);
  for (size_t i = 0; i < count; i++) {
    fprintf (fp, "%.17g", v[i]);
    if (i + 1 < count)
      fprintf (fp, ", ");
  }

  fprintf (fp, "]\n");
}

void sensor_print (FILE* fp, const Sensor* s)
{
    yaml_print_string(fp, "  - name", s->name);

    if (0 != s -> n_values) {
      print_double_array (fp, "    x_values", s -> x_values, s -> n_values);
      print_double_array (fp, "    y_values", s -> y_values, s -> n_values);
    }

    fprintf (fp, "    can_id: 0x%x\n", s -> can_id);
    fprintf (fp, "    can_data_offset: %d\n", s -> can_data_offset);
    fprintf (fp, "    can_data_width: %d\n", s -> can_data_width);

    if (!isnan (s -> offset) && (0 != s -> offset)) {
      fprintf (fp, "    offset: %.17g\n", s -> offset);
    }
    
    if (!isnan (s -> scale) && (1.0 != s -> scale)) {
      fprintf (fp, "    scale: %.17g\n", s -> scale);
    }

    if (s -> multiplexed) {
      fprintf(fp, "    multiplexed: true\n");
      fprintf(fp, "    multiplexer_value: %u\n", s->multiplexer_value);
      fprintf(fp, "    multiplexer_offset: %u\n", s->multiplexer_offset);
    }

    fprintf(fp, "    signed: %s\n", s->is_signed ? "true" : "false");
    fprintf(fp, "    little_endian: %s\n", s->little_endian ? "true" : "false");
    fprintf(fp, "    register: %u\n", s->data_register_id);
    fprintf(fp, "    timeout: %" G_GINT64_FORMAT "\n", register_get_timeout(s->data_register_id));

}
  
