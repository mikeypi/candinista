#include <math.h>
#include <gtk/gtk.h>
#include <stdio.h>

#include "panel.h"
#include "panel_specs.h"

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
  case VERTICAL_LINEAR_PRESSURE_PANEL:
    return "vertical_linear_pressure";
  case VERTICAL_LINEAR_TEMPERATURE_PANEL:
    return "vertical_linear_temperature";
  case INFO_PANEL:
    return ("info");
  case TPMS_PANEL:
    return ("tpms");
  case GPS_DRIVING_PANEL:
    return "gps_driving";
  case GPS_PANEL:
    return ("gps");
  case TEXT_PANEL:
    return ("text");
  case UNKNOWN_PANEL:
  default:
    return ("unknown panel type");
  }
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
  case VERTICAL_LINEAR_PRESSURE_PANEL:
  case VERTICAL_LINEAR_TEMPERATURE_PANEL:
    p = create_linear_gauge_panel();
    break;
  case INFO_PANEL:
    p = create_info_panel();
    break;
  case TPMS_PANEL:
    p = create_tpms_panel();
    break;
  case GPS_DRIVING_PANEL:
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
  if (type == GPS_DRIVING_PANEL)
    ((GPSPanel *)p)->units = MPH;
  p->row_span = p->column_span = 1;
  p->background_color = DEFAULT_BACKGROUND_RGB;
  p->foreground_color = DEFAULT_FOREGROUND_RGB;
  p->high_warn_color = DEFAULT_HIGH_WARN_RGB;
  p->low_warn_color = DEFAULT_LOW_WARN_RGB;
  return p;
}

bool panel_finalize(Panel *p) {
  return !p->vtable->finalize || p->vtable->finalize(p);
}

void panel_destroy(Panel *p) {
  if (!p) return;
  if (p->vtable->destroy) p->vtable->destroy(p);
  free(p);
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
    *foreground_color = get_fg_color(p, raw);
    return true;
  case TIMEOUT:
    if (!isfinite(raw)) return false;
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

bool panel_update_value(const Panel *p, PanelValue *sample) {
  double raw;
  guint64 revision = 0;
  register_state state = STALE;
  if (p->data_register_id_count)
    state = register_read_group_revision(p->data_register_ids, 1, &raw, &revision);
  if (sample->revision == revision && sample->state == state)
    return false;
  sample->revision = revision;
  sample->state = state;
  sample->available = (state == VALID || state == TIMEOUT) && isfinite(raw);
  if (sample->available) {
    sample->value = raw;
    sample->color = state == TIMEOUT ? p->timeout_warn_color : get_fg_color(p, sample->value);
  }
  return true;
}
