#ifndef SENSOR_H
#define SENSOR_H

#include <linux/types.h>
#include <linux/can.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define LITTLENDIAN 0
#define BIGENDIAN 1

struct Sensor {
  char *name; /* only used for debugging */
  uint32_t can_id;
  int can_data_offset;
  int can_data_width;
  double *x_values;
  double *y_values;
  size_t n_values;
  double offset;
  double scale;
  bool has_raw_min;
  double raw_min;
  bool has_raw_max;
  double raw_max;
  bool has_raw_invalid;
  double raw_invalid;

  uint32_t mask; /* zero means unmasked */
  bool is_signed;
  unsigned int little_endian;
  unsigned int data_register_id;
  char *register_name; /* owned symbolic configuration name */
  unsigned int multiplexer_offset;
  unsigned int multiplexer_value;
  bool multiplexed;
};

typedef struct Sensor Sensor;

static inline const char *sensor_get_name(const Sensor *s) { return s->name; }
static inline int sensor_get_can_id(const Sensor *s) { return s->can_id; }
static inline int sensor_get_can_data_offset(const Sensor *s) {
  return s->can_data_offset;
}
static inline int sensor_get_can_data_width(const Sensor *s) {
  return s->can_data_width;
}
static inline const double *sensor_get_x_values(const Sensor *s) {
  return s->x_values;
}
static inline const double *sensor_get_y_values(const Sensor *s) {
  return s->y_values;
}
static inline int sensor_get_n_values(const Sensor *s) { return s->n_values; };

static inline double sensor_get_offset(const Sensor *s) { return s->offset; }
static inline double sensor_get_scale(const Sensor *s) { return s->scale; }

/* Returns false for a malformed field; leaves result unchanged on failure. */
/* Raw limits apply to the decoded integer, before calibration. */
bool sensor_raw_valid(const Sensor *s, double raw);
bool sensor_decode(const Sensor *s, const struct can_frame *frame,
                   double *result);

void sensor_destroy(Sensor *);
void sensor_print(FILE *fp, const Sensor *s);
#endif
