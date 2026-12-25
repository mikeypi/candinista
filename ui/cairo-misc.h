#ifndef CAIROMISC_H
#define CAIROMISC_H

#include "panel.h"
#include <gtk/gtk.h>
#include <stddef.h>

typedef enum warning_level { NO_WARN, LOW_WARN, HIGH_WARN } warning_level;

#define DEFAULT_OUTPUT_FORMAT "%.0f"
#define DEFAULT_START_ANGLE (4 * M_PI / 4)
#define DEFAULT_END_ANGLE (9 * M_PI / 4)
#define DEFAULT_SEGMENT_COUNT (20)
#define DEFAULT_SEGMENT_GAP_SIZE (0.03)
#define DEFAULT_RADIUS 120
#define DEFAULT_LABEL_FONT_SIZE 30
#define DEFAULT_VALUE_FONT_SIZE 65

#define DEFAULT_BARGRAPH_ORIGIN_X 20
#define DEFAULT_BARGRAPH_ORIGIN_Y 15
#define DEFAULT_BARGRAPH_WIDTH 300
#define DEFAULT_BARGRAPH_HEIGHT 160
#define DEFAULT_BARGRPAH_SEGMENT_COUNT 16

extern void draw_cairo_info_panel(GtkDrawingArea *, cairo_t *, int, int,
                                  gpointer);

extern gboolean update_cairo_gauge_panel_value(gpointer);
extern void draw_cairo_gauge_panel(GtkDrawingArea *, cairo_t *, int, int,
                                   gpointer);

extern gboolean update_cairo_bargraph_panel_value(gpointer);
extern void draw_cairo_bargraph_panel(GtkDrawingArea *, cairo_t *, int, int,
                                      gpointer);

extern void set_rgba_for_burn_in(cairo_t *, warning_level);
extern void set_rgba_for_foreground(cairo_t *, warning_level);
extern void set_rgba_for_background(cairo_t *);
typedef enum { TEXT_LEFT, TEXT_CENTER, TEXT_RIGHT } TextAlignment;
extern void draw_text(cairo_t *, double, double, const char *, TextAlignment);
extern void set_label_font(cairo_t *, double);
extern void draw_label(cairo_t *, double, double, const char *, unsigned int);
extern void draw_units(cairo_t *, double, double, unit_type, unsigned int);
extern void draw_scale_value(cairo_t *, double, double, double, int,
                             unsigned int);
extern void set_digital_font(cairo_t *, double);
extern double draw_numeric_field(cairo_t *, double, double, const char *, int);
extern void draw_digital_value(cairo_t *, double, double, const char *,
                               double, int, unsigned int, bool, bool);

typedef enum { VALUE_STANDARD, VALUE_COMPACT } ValueLayout;
extern void draw_formatted_value(cairo_t *, double, double, double,
                                 const char *, double, ValueLayout,
                                 unsigned int, bool, bool);

extern void rounded_rectangle(cairo_t *, double, double, double, double,
                              double);

extern void set_rgba(cairo_t *cr, unsigned int color, double alpha);
extern unsigned int theme_foreground(const Panel *);
extern void draw_vfd_segment(cairo_t *, const Panel *, double, double, double, double,
                             unsigned int, bool, double);
extern int vfd_ticks(double min, double max, double ticks[8]);
extern void draw_vfd_units(cairo_t *, double, double, unit_type, unsigned int);

/* Apply a centered, uniform transform. Caller saves/restores the context.
 * Returns false for invalid dimensions, without modifying the context. */
extern bool cairo_scale_to_fit(cairo_t *cr, double width, double height,
                               double logical_width, double logical_height);

extern void draw_panel_background(cairo_t *cr, const Panel *p, int width,
                                  int height);

extern void draw_panel_border(cairo_t *cr, const Panel *p, int width,
                              int height);

/* On success, caller owns one saved Cairo state and must restore it. */
extern void draw_unavailable_sample(cairo_t *, const Panel *, const char *, int, int, register_state);
extern bool begin_panel_draw(cairo_t *, const Panel *, int, int);
/* Requires a successful begin_panel_draw; restores state on failure. */
extern bool begin_panel_content(cairo_t *, int, int, double, double, bool);
/* Align ink bounds (including side bearings), retaining the baseline. */
extern void draw_ink_aligned_text(cairo_t *, double, double, const char *, bool);

extern void theme_font(cairo_t *, const Panel *, double, bool);
extern void analog_face(cairo_t *, const Panel *, double, double);
extern void draw_palette_warning(cairo_t *, const Panel *, ColorRole, int, int);

#endif
