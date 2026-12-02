#ifndef SENSOR_H
#define SENSOR_H

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <linux/types.h>

#define LITTLENDIAN 0
#define BIGENDIAN 1

struct Sensor {
    char  *name; /* only used for debugging */
    uint32_t can_id;
    int can_data_offset;
    int can_data_width;
    double* x_values;
    double* y_values;
    size_t n_values;
    double offset;
    double scale;
    bool is_signed;
    unsigned int little_endian;
    unsigned int data_register_id;
    unsigned int multiplexer_offset;
    unsigned int multiplexer_value;
    bool multiplexed;
};

typedef struct Sensor Sensor;

static inline const char *sensor_get_name (const Sensor *s)                         { return s -> name; }
static inline int sensor_get_can_id (const Sensor *s)                               { return s -> can_id; }
static inline int sensor_get_can_data_offset (const Sensor *s)                      { return s -> can_data_offset; }
static inline int sensor_get_can_data_width (const Sensor *s)                       { return s -> can_data_width; }
static inline double* sensor_get_x_values (const Sensor *s)                         { return s -> x_values; }
static inline double* sensor_get_y_values (const Sensor *s)                         { return s -> y_values; }
static inline int sensor_get_n_values (const Sensor *s)                             { return s -> n_values; };

static inline double sensor_get_offset (const Sensor *s)                            { return s -> offset; }
static inline double sensor_get_scale (const Sensor *s)                             { return s -> scale; }

void    sensor_destroy (Sensor*);
void    sensor_print (FILE* fp, const Sensor* s);
#endif
