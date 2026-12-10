#ifndef THEME_H
#define THEME_H

#include "panel_specs.h"
#include <cairo.h>

typedef struct {
  const char *label_font;
  const char *value_font;
  cairo_font_slant_t value_slant;
  cairo_font_weight_t value_weight;
  bool override_background;
  bool gauge_only_background;
  bool suppress_border;
  bool override_border;
  bool override_foreground;
  bool override_warning;
  unsigned int background, border, foreground, warning;
} ThemeStyle;

typedef struct ThemeVTable {
  ThemeStyle style;
  void (*draw_radial)(cairo_t *, const RadialPanel *);
  void (*draw_linear)(cairo_t *, const LinearPanel *, int, int);
  void (*draw_gps_driving)(cairo_t *, const GPSPanel *, int, int);
  void (*draw_gps)(cairo_t *, const GPSPanel *, int, int);
  void (*draw_tpms)(cairo_t *, const TPMSPanel *, double, double);
} ThemeVTable;

/* Unknown themes use the classic renderer, as before. */
const ThemeVTable *theme_get(DisplayTheme theme);

#endif
