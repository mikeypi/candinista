#include "configuration.h"
#include "cyaml-config.h"

Configuration *configuration_load(const char *path) {
  Configuration *d = calloc(1, sizeof(*d));
  if (!d) return NULL;
  gint64 *timeouts = NULL;
  if (!cyaml_load_configuration(path, d, &timeouts)) {
    configuration_free(d);
    return NULL;
  }
  for (int i = 0; i < d->sensor_count; ++i)
    register_set_timeout(d->sensors[i].data_register_id, timeouts[i]);
  free(timeouts);
  return d;
}

static int comp_panels(const void *elem1, const void *elem2) {
  const Panel *p1 = *(const Panel **)elem1;
  const Panel *p2 = *(const Panel **)elem2;

  if (p1 -> row_index != p2 -> row_index)
    return p1 -> row_index > p2 -> row_index ? 1 : -1;
  if (p1 -> column_index != p2 -> column_index)
    return p1 -> column_index > p2 -> column_index ? 1 : -1;
  if (p1 -> layer_index != p2 -> layer_index)
    return p1 -> layer_index > p2 -> layer_index ? 1 : -1;
  return 0;
}

static int comp_sensors(const void *elem1, const void *elem2) {
  const Sensor *s1 = (const Sensor *)elem1;
  const Sensor *s2 = (const Sensor *)elem2;

  if (s1 -> can_id != s2 -> can_id)
    return s1 -> can_id > s2 -> can_id ? 1 : -1;
  if (s1 -> can_data_offset != s2 -> can_data_offset)
    return s1 -> can_data_offset > s2 -> can_data_offset ? 1 : -1;
  if (s1 -> can_data_offset != s2 -> can_data_offset)
    return s1 -> can_data_offset > s2 -> can_data_offset ? 1 : -1;
  return 0;
}

void configuration_build_tables(Configuration *cfg) {
  qsort(cfg -> panels, cfg -> panel_count, sizeof(Panel *), comp_panels);

  Panel **p = cfg -> panels;
  while (p < cfg -> panels + cfg -> panel_count) {
    Panel **q = p;

    while (q < cfg -> panels + cfg -> panel_count) {
      (*q) -> visible = 0;

      if ((q - p) == 0) {
        (*q) -> visible = 1;
      }

      if (((*p) -> row_index != (*q) -> row_index) ||
          ((*p) -> column_index != (*q) -> column_index)) {
        break;
      }

      q++;
    }

    p = q;
  }

  qsort(cfg -> sensors, cfg -> sensor_count, sizeof(Sensor), comp_sensors);

  cfg -> sensor_hash_table = g_hash_table_new(g_direct_hash, g_direct_equal);

  Sensor *s = cfg -> sensors;
  while (s < cfg -> sensors + cfg -> sensor_count) {
      uint32_t can_id = s -> can_id;
      g_hash_table_insert(cfg -> sensor_hash_table, GINT_TO_POINTER(can_id),
                        s);
    do {
      s++;
    } while ((s < cfg -> sensors + cfg -> sensor_count) && (s -> can_id == can_id));
  }
}

void configuration_free(Configuration *d) {
  if (!d) return;
  if (d->sensor_hash_table) g_hash_table_destroy(d->sensor_hash_table);
  for (int i = 0; i < d->panel_count; ++i) panel_destroy(d->panels[i]);
  for (int i = 0; i < d->sensor_count; ++i) {
    free(d->sensors[i].name);
    free(d->sensors[i].x_values);
    free(d->sensors[i].y_values);
  }
  free(d->panels);
  free(d->sensors);
  free(d);
}

bool configuration_save(FILE *fp, const Configuration *cfg) {
  return cyaml_write_configuration(fp, cfg);
}
