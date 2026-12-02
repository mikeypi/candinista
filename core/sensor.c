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
    fprintf (fp, "%g", v[i]);
    if (i + 1 < count)
      fprintf (fp, ", ");
  }

  fprintf (fp, "]\n");
}

void sensor_print (FILE* fp, const Sensor* s)
{
    fprintf (fp, "  - name: \"%s\"\n", s -> name);

    if (0 != s -> n_values) {
      print_double_array (fp, "    x_values", s -> x_values, s -> n_values);
      print_double_array (fp, "    y_values", s -> y_values, s -> n_values);
    }

    fprintf (fp, "    can_id: 0x%x\n", s -> can_id);
    fprintf (fp, "    can_data_offset: %d\n", s -> can_data_offset);
    fprintf (fp, "    can_data_width: %d\n", s -> can_data_width);

    if (!isnan (s -> offset) && (0 != s -> offset)) {
      fprintf (fp, "    offset: %g\n", s -> offset);
    }
    
    if (!isnan (s -> scale) && (1.0 != s -> scale)) {
      fprintf (fp, "    scale: %g\n", s -> scale);
    }

    if (s -> multiplexed) {
      fprintf(stderr, "    multiplexer_value: %d", s -> multiplexer_value);
      fprintf(stderr, "    multiplexer_offset: %d", s -> multiplexer_offset);
    }

    fprintf(fp, "    data_register_id: %d\n", s -> data_register_id);

}
  
