#ifndef YAMLLOADER_H
#define YAMLLOADER_H

#include "sensor.h"
#include "panel.h"

typedef struct {
    Sensor* sensors;
    int sensor_count;

    Panel** panels;
    int panel_count;
} Configuration;

Configuration* configuration_load_yaml (const char *path);

void cfg_build_tables (Configuration* cfg);
void cfg_free (Configuration*);

extern Configuration* cfg;
#endif
