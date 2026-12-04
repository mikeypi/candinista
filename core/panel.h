#ifndef PANEL_H
#define PANEL_H

#include "registers.h"
#include "units.h"
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#define DEFAULT_TIMEOUT 600

#define XRED_RGB 0xff0000
#define XBLUE_RGB 0xe0e0e0
#define XORANGE_RGB 0xffa600
#define XBLACK_RGB 0x000000
#define XGRAY_RGB 0x333333

#define DEFAULT_HIGH_WARN_RGB XRED_RGB
#define DEFAULT_LOW_WARN_RGB XBLUE_RGB
#define DEFAULT_FOREGROUND_RGB XORANGE_RGB
#define DEFAULT_BACKGROUND_RGB XBLACK_RGB

typedef enum panel_type {
  RADIAL_PRESSURE_PANEL,
  RADIAL_TEMPERATURE_PANEL,
  LINEAR_PRESSURE_PANEL,
  LINEAR_TEMPERATURE_PANEL,
  INFO_PANEL,
  TPMS_PANEL,
  GPS_PANEL,
  TEXT_PANEL,
  UNKNOWN_PANEL
} panel_type;

char *string_from_panel_type_enum(const panel_type t);

typedef struct Panel Panel;

/* Only used to create panels */

typedef struct {
  double value;
  int color;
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
  void (*print)(FILE *fp, const Panel *g);
  bool (*set_parameter)(Panel *p, const char *key, const char *value);
  void (*finalize)(Panel *p);
};

typedef struct Panel {
  const struct PanelVTable *vtable;
  panel_type type;
  int row_index;
  int column_index;
  int layer_index;
  bool border;

  double low_warn;
  double high_warn;

  int foreground_color;
  int background_color;
  int high_warn_color;
  int low_warn_color;
  int timeout_warn_color;

  bool visible;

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
void panel_finalize(Panel *p);
bool panel_update(Panel *p);
bool panel_revision_changed(PanelRevision *previous, guint64 revision, register_state state);
bool panel_update_value(const Panel *p, unit_type units, PanelValue *sample);

/* base functions (work for all panel types) */
static inline int panel_get_column_index(const Panel *g) {
  return (g->column_index);
}
static inline int panel_get_row_index(const Panel *g) { return (g->row_index); }
static inline int panel_get_layer_index(const Panel *g) {
  return (g->layer_index);
}
static inline panel_type panel_get_type(const Panel *g) { return (g->type); }
static inline void panel_destroy(Panel *g) { free(g); }

/* Returns false if no sample is available to draw. */
bool panel_read_value(const Panel *p, unsigned int index, unit_type units,
                      double *value, int *foreground_color);

int get_fg_color(const Panel *g, const double value);

/* virtual functions */
void panel_print(FILE *fp, const Panel *g);
// void   panel_draw (Panel* g, void* cairo_ctx);
#endif
