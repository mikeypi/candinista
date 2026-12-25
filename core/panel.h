#ifndef PANEL_H
#define PANEL_H

#include "appearance.h"
#include "registers.h"
#include "units.h"
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define DEFAULT_TIMEOUT 600

typedef enum panel_type {
  RADIAL_PRESSURE_PANEL,
  RADIAL_TEMPERATURE_PANEL,
  LINEAR_PRESSURE_PANEL,
  LINEAR_TEMPERATURE_PANEL,
  INFO_PANEL,
  TPMS_PANEL,
  GPS_PANEL,
  TEXT_PANEL,
  VERTICAL_LINEAR_PRESSURE_PANEL,
  VERTICAL_LINEAR_TEMPERATURE_PANEL,
  GPS_DRIVING_PANEL,
  UNKNOWN_PANEL
} panel_type;

char *string_from_panel_type_enum(const panel_type t);

typedef struct Panel Panel;

/* Only used to create panels */

typedef struct {
  double value;
  ColorRole color_role;
  bool available;
  guint64 revision;
  register_state state;
} PanelValue;

typedef struct {
  guint64 revision;
  register_state state;
  bool initialized;
} PanelRevision;

struct PanelVTable {
  GtkDrawingAreaDrawFunc draw;
  bool (*update)(Panel *p);
  bool (*finalize)(Panel *p);
  void (*destroy)(Panel *p);
};

typedef struct Panel {
  const struct PanelVTable *vtable;
  panel_type type;
  int row_index;
  int column_index;
  int layer_index;
  int row_span, column_span;
  bool border;
  DisplayTheme theme;
  const ColorTheme *color_theme; /* shared, immutable */
  double glow;
  double background_blend; /* 0 = black, 1 = unchanged */

  double low_warn;
  double high_warn;

  unsigned int data_register_ids[RLAST - RZERO];
  unsigned int data_register_id_count;
} Panel;

/* lifecycle */
Panel *create_linear_gauge_panel(void);
Panel *create_radial_gauge_panel(void);
Panel *create_info_panel(void);
Panel *create_tpms_panel(void);
Panel *create_gps_panel(void);
Panel *create_text_panel(void);
Panel *panel_create(panel_type type);
bool panel_finalize(Panel *p);
bool panel_update(Panel *p);
bool panel_revision_changed(PanelRevision *previous, guint64 revision, register_state state);
bool panel_update_value(const Panel *p, PanelValue *sample);

/* base functions (work for all panel types) */
static inline int panel_get_column_index(const Panel *g) {
  return (g -> column_index);
}
static inline int panel_get_row_index(const Panel *g) { return (g -> row_index); }
static inline int panel_get_layer_index(const Panel *g) {
  return (g -> layer_index);
}
static inline panel_type panel_get_type(const Panel *g) { return (g -> type); }
void panel_destroy(Panel *p);

/* Returns false if no sample is available to draw. */
bool panel_read_value(const Panel *p, unsigned int index, unit_type units,
                      double *value, int *foreground_color);

ColorRole panel_value_role(const Panel *p, double value, register_state state);

static inline unsigned int panel_theme_rgb(const Panel *p, ColorRole role) {
  unsigned int rgb = color_theme_rgb(p->color_theme, role);
  return role == COLOR_BACKGROUND ? color_background_blend(rgb, p->background_blend) : rgb;
}

#endif
