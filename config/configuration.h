#ifndef CONFIGURATION_H
#define CONFIGURATION_H

#include "panel.h"
#include "sensor.h"

typedef struct {
  Sensor *sensors;
  int sensor_count;

  Panel **panels;
  int panel_count;
  GHashTable *sensor_hash_table;
} Configuration;

Configuration *configuration_load(const char *path);

bool configuration_save(FILE *fp, const Configuration *cfg);

void configuration_build_tables(Configuration *cfg);
void configuration_free(Configuration *);

extern Configuration *cfg;
#endif
