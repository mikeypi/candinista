#include <gtk/gtk.h>
#include <stdio.h>

#include "panel.h"

char *string_from_panel_type_enum(const panel_type t) {
  switch (t) {
  case RADIAL_PRESSURE_PANEL:
    return ("radial_pressure");
  case RADIAL_TEMPERATURE_PANEL:
    return ("radial_temperature");
  case LINEAR_PRESSURE_PANEL:
    return ("linear_pressure");
  case LINEAR_TEMPERATURE_PANEL:
    return ("linear_temperature");
  case INFO_PANEL:
    return ("info");
  case TPMS_PANEL:
    return ("tpms");
  case GPS_PANEL:
    return ("gps");
  case UNKNOWN_PANEL:
  default:
    return ("unknown panel type");
  }
}

static void print_int_array(FILE *fp, const char *label, unsigned int *v,
                            size_t count) {
  fprintf(fp, "%s: [", label);
  for (size_t i = 0; i < count; i++) {
    fprintf(fp, "%d", v[i]);
    if (i + 1 < count)
      fprintf(fp, ", ");
  }

  fprintf(fp, "]\n");
}

void panel_print(FILE *fp, const Panel *g) {
  fprintf(fp, "  - type: %s\n", string_from_panel_type_enum(g->type));

  fprintf(fp, "    row_index: %d\n", g->row_index);
  fprintf(fp, "    column_index: %d\n", g->column_index);
  fprintf(fp, "    layer_index: %d\n", g->layer_index);

  if (0 != g->border) {
    fprintf(fp, "    border: %d\n", g->border);
  }

  if (DEFAULT_FOREGROUND_RGB != g->foreground_color) {
    fprintf(fp, "    foreground_color: 0x%x\n", g->foreground_color);
  }

  if (DEFAULT_BACKGROUND_RGB != g->background_color) {
    fprintf(fp, "    background_color: 0x%x\n", g->background_color);
  }

  if (DEFAULT_HIGH_WARN_RGB != g->high_warn_color) {
    fprintf(fp, "    high_warn_color: 0x%x\n", g->high_warn_color);
  }

  if (DEFAULT_LOW_WARN_RGB != g->low_warn_color) {
    fprintf(fp, "    low_warn_color: 0x%x\n", g->low_warn_color);
  }

  g->vtable->print(fp, g);

  print_int_array(fp, "    register indicies",
                  (unsigned int *)g->data_register_ids,
                  g->data_register_id_count);
}

Panel *panel_create(panel_type type) {
  Panel *p = NULL;
  switch (type) {
  case RADIAL_PRESSURE_PANEL:
  case RADIAL_TEMPERATURE_PANEL:
    p = create_radial_gauge_panel();
    break;
  case LINEAR_PRESSURE_PANEL:
  case LINEAR_TEMPERATURE_PANEL:
    p = create_linear_gauge_panel();
    break;
  case INFO_PANEL:
    p = create_info_panel();
    break;
  case TPMS_PANEL:
    p = create_tpms_panel();
    break;
  case GPS_PANEL:
    p = create_gps_panel();
    break;
  case TEXT_PANEL:
    p = create_text_panel();
    break;
  default:
    return NULL;
  }

  if (!p)
    return NULL;
  p->type = type;
  p->background_color = DEFAULT_BACKGROUND_RGB;
  p->foreground_color = DEFAULT_FOREGROUND_RGB;
  p->high_warn_color = DEFAULT_HIGH_WARN_RGB;
  p->low_warn_color = DEFAULT_LOW_WARN_RGB;
  return p;
}

void panel_finalize(Panel *p) {
  if (p->vtable->finalize)
    p->vtable->finalize(p);
}

int get_fg_color(const Panel *g, const double value) {
  if ((g->high_warn == g->low_warn) || (isnan(value))) {
    return (g->foreground_color);
  }

  if (value > g->high_warn) {
    return (g->high_warn_color);
  }

  if (value < g->low_warn) {
    return (g->low_warn_color);
  }

  return (g->foreground_color);
}

/* Read a panel register and prepare its display value and color. */
bool panel_read_value(const Panel *p, unsigned int index, unit_type units,
                      double *value, int *foreground_color) {
  double raw;

  if (index >= p->data_register_id_count || index >= RLAST - RZERO)
    return false;

  switch (register_read(p->data_register_ids[index], &raw)) {
  case VALID:
    *value = convert_units(raw, units);
    *foreground_color = get_fg_color(p, *value);
    return true;
  case TIMEOUT:
    *value = convert_units(raw, units);
    *foreground_color = p->timeout_warn_color;
    return true;
  case STALE:
  default:
    return false;
  }
}

bool panel_update(Panel *p) {
  return !p->vtable->update || p->vtable->update(p);
}

bool panel_revision_changed(PanelRevision *previous, guint64 revision,
                            register_state state) {
  bool changed = !previous->initialized || previous->revision != revision ||
                 previous->state != state;
  *previous = (PanelRevision){revision, state, true};
  return changed;
}

bool panel_update_value(const Panel *p, unit_type units, PanelValue *sample) {
  double raw;
  guint64 revision = 0;
  register_state state = STALE;
  if (p->data_register_id_count)
    state = register_read_group_revision(p->data_register_ids, 1, &raw, &revision);
  if (sample->revision == revision && sample->state == state)
    return false;
  sample->revision = revision;
  sample->state = state;
  sample->available = state != STALE;
  if (sample->available) {
    sample->value = convert_units(raw, units);
    sample->color = state == TIMEOUT ? p->timeout_warn_color : get_fg_color(p, sample->value);
  }
  return true;
}
