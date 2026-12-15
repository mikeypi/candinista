#include "yaml-output.h"
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "registers.h"
#include "sensor.h"
#include "candinista.h"

void sensor_destroy(Sensor *s) {
  fprintf(stderr, "freeing %s\n", s -> name);
  free(s -> name);
  free(s -> register_name);
  free(s -> x_values);
  free(s -> y_values);
  free(s);
}

static void print_double_array(FILE *fp, const char *label, const double *v,
                               size_t count) {
  fprintf(fp, "%s: [", label);
  for (size_t i = 0; i < count; i++) {
    fprintf(fp, "%.17g", v[i]);
    if (i + 1 < count)
      fprintf(fp, ", ");
  }

  fprintf(fp, "]\n");
}

void sensor_print(FILE *fp, const Sensor *s) {
  yaml_print_string(fp, "  - name", s -> name);

  if (0 != s -> n_values) {
    print_double_array(fp, "    x_values", s -> x_values, s -> n_values);
    print_double_array(fp, "    y_values", s -> y_values, s -> n_values);
  }

  fprintf(fp, "    can_id: 0x%x\n", s -> can_id);
  fprintf(fp, "    can_data_offset: %d\n", s -> can_data_offset);
  fprintf(fp, "    can_data_width: %d\n", s -> can_data_width);

  if (!isnan(s -> offset) && (0 != s -> offset)) {
    fprintf(fp, "    offset: %.17g\n", s -> offset);
  }

  if (!isnan(s -> scale) && (1.0 != s -> scale)) {
    fprintf(fp, "    scale: %.17g\n", s -> scale);
  }

  if (s->has_raw_min) fprintf(fp, "    raw_min: %.17g\n", s->raw_min);
  if (s->has_raw_max) fprintf(fp, "    raw_max: %.17g\n", s->raw_max);
  if (s->has_raw_invalid) fprintf(fp, "    raw_invalid: %.17g\n", s->raw_invalid);
  if (s->mask) fprintf(fp, "    mask: %u\n", s->mask);
  if (s -> multiplexed) {
    fprintf(fp, "    multiplexed: true\n");
    fprintf(fp, "    multiplexer_value: %u\n", s -> multiplexer_value);
    fprintf(fp, "    multiplexer_offset: %u\n", s -> multiplexer_offset);
  }

  fprintf(fp, "    signed: %s\n", s -> is_signed ? "true" : "false");
  fprintf(fp, "    little_endian: %s\n", s -> little_endian ? "true" : "false");
  yaml_print_string(fp, "    register", s -> register_name);
  fprintf(fp, "    timeout: %" G_GINT64_FORMAT "\n",
          register_get_timeout(s -> data_register_id));
}

bool sensor_raw_valid(const Sensor *s, double raw) {
  return isfinite(raw) &&
      (!s->has_raw_min || raw >= s->raw_min) &&
      (!s->has_raw_max || raw <= s->raw_max) &&
      (!s->has_raw_invalid || raw != s->raw_invalid);
}

/* Decode a field after CAN ID and multiplexer selection. */
bool sensor_decode(const Sensor *s, const struct can_frame *frame,
                   double *result) {
    int offset = sensor_get_can_data_offset (s);
    int width = sensor_get_can_data_width(s);

    if (offset < 0 || width < 1 || width > 4 || offset + width > CAN_MAX_DLEN || offset + width > frame -> len) {
        fprintf(
            stderr,
            "Unsupported CAN BUS field width %d or offset %d for CAN ID %x\n",
            width, offset, s -> can_id);
        return false;
    }

    uint32_t x = 0;

    if (!s -> little_endian) {
        for (int i = 0; i < width; i++) {
            x = (x << 8) | frame -> data[offset + i];
        }
    } else {
        for (int i = 0; i < width; i++) {
            x |= (uint32_t) frame -> data[offset + i] << (8 * i);
        }
    }

    if (s->mask) x &= s->mask;

    /* Convert to signed or unsigned engineering value. */

    double value = (double) x;

    if (s -> is_signed) {
        int bits = width * 8;

        if (x & (UINT32_C(1) << (bits - 1))) {
            value -= (double) (UINT64_C(1) << bits);
        }
    }

    if (!sensor_raw_valid(s, value)) {
        *result = NAN;
        return true;
    }

    if (0 != sensor_get_n_values (s)) {
        /* apply interpolation */
        value = linear_interpolate (value,
                                    sensor_get_x_values (s),
                                    sensor_get_y_values (s),
                                    sensor_get_n_values (s));
    }

    value *= sensor_get_scale (s);
    value += sensor_get_offset (s);

    *result = value;
    return true;
}
