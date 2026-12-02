#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>

#include "candinista.h"
#include "panel.h"
#include "sensor.h"
#include "units.h"
#include "yaml-loader.h"
#include "yaml-printer.h"

void sensor_print_config(FILE *fp, Configuration *cfg) {
  for (int i = 0; i < cfg->sensor_count; i++) {
    sensor_print(fp, &cfg->sensors[i]);
    fprintf(fp, "\n");
  }
}

void configuration_print(FILE *fp, const Configuration *d) {
  if (!d) {
    fprintf(fp, "Configuration: (null)\n");
    return;
  }

  fprintf(fp, d->sensor_count ? "sensors:\n" : "sensors: []\n");
  for (int i = 0; i < d->sensor_count; i++) {
    sensor_print(fp, &d->sensors[i]);
    fprintf(fp, "\n");
  }

  fprintf(fp, d->panel_count ? "\npanels:\n" : "\npanels: []\n");
  for (int i = 0; i < d->panel_count; i++) {
    panel_print(fp, d->panels[i]);
    fprintf(fp, "\n");
  }
}
