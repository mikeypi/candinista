#ifndef CONFIGURATION_H
#define CONFIGURATION_H

#include "panel.h"
#include "sensor.h"

typedef struct {
  uint32_t can_id;
  unsigned int interval_ms;
} LoggingFrame;

#define DEFAULT_LOG_INTERVAL_MS 100u

typedef struct {
  DisplayTheme theme;
  double glow;
  Sensor *sensors;
  int sensor_count;

  Panel **panels;
  int panel_count;
  GHashTable *sensor_hash_table;
  unsigned int logging_default_interval_ms;
  LoggingFrame *logging_frames;
  unsigned int logging_frame_count;
} Configuration;

Configuration *configuration_load(const char *path);

bool configuration_save(FILE *fp, const Configuration *cfg);

void configuration_build_tables(Configuration *cfg);
void configuration_free(Configuration *);

extern Configuration *cfg;
#endif
