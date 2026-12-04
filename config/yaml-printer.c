#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>

#include "candinista.h"
#include "panel.h"
#include "sensor.h"
#include "units.h"
#include "yaml-loader.h"
#include "yaml-printer.h"
#include "cyaml-config.h"

void sensor_print_config(FILE *fp, Configuration *cfg) {
  for (int i = 0; i < cfg->sensor_count; i++) {
    sensor_print(fp, &cfg->sensors[i]);
    fprintf(fp, "\n");
  }
}

bool configuration_print(FILE *fp, const Configuration *d) {
  return cyaml_write_configuration(fp, d);
}
