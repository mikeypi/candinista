#ifndef CONFIGURATION_H
#define CONFIGURATION_H

#include "panel.h"
#include "sensor.h"
#include "logging-policy.h"

#define DEFAULT_LOG_INTERVAL_MS 100u

typedef struct {
  DisplayTheme theme; /* gauge style (legacy member name) */
  AppearanceProfile profiles[DISPLAY_STYLE_COUNT];
  bool style_profiles; /* export explicit profiles rather than flat defaults */
  Sensor *sensors;
  int sensor_count;

  Panel **panels;
  int panel_count;
  GHashTable *sensor_hash_table;
  unsigned int logging_default_interval_ms;
  bool logging_default_disabled;
  LoggingFrame *logging_frames;
  unsigned int logging_frame_count;
} Configuration;

Configuration *configuration_load(const char *path);

bool configuration_save(FILE *fp, const Configuration *cfg);

/* Apply a complete appearance profile to every panel, including hidden layers.
 * Call on the GTK thread once the UI is running. */
void configuration_apply_style(Configuration *cfg, DisplayTheme style);
void configuration_build_tables(Configuration *cfg);
void configuration_free(Configuration *);

extern Configuration *cfg;
#endif
