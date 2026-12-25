#include <assert.h>
#include <gtk/gtk.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysinfo.h>
#include <time.h>

#include "cairo-misc.h"
#include "panel.h"
#include "panel_specs.h"
#include "units.h"

static bool info_update(Panel *p) {
  InfoPanel *rp = (InfoPanel *)p;
  gint64 now = g_get_monotonic_time();
  if (now < rp->next_update)
    return false;
  rp->next_update = now + G_USEC_PER_SEC;

  char lines[3][80] = {{0}};
  time_t timer = time(NULL);
  struct tm *local = localtime(&timer);
  if (!local || !strftime(lines[0], sizeof lines[0], "%a %b %e %H:%M:%S %Y", local))
    snprintf(lines[0], sizeof lines[0], "Time unavailable");

  FILE *f = fopen("/proc/loadavg", "r");
  double a, b, c;
  if (f && fscanf(f, "%lf %lf %lf", &a, &b, &c) == 3)
    snprintf(lines[1], sizeof lines[1], "Load avg: %.2f %.2f %.2f", a, b, c);
  else
    snprintf(lines[1], sizeof lines[1], "Load avg: unavailable");
  if (f)
    fclose(f);

  f = fopen("/sys/class/thermal/thermal_zone0/temp", "r");
  int temp;
  if (f && fscanf(f, "%d", &temp) == 1)
    snprintf(lines[2], sizeof lines[2], "CPU temp: %.1f°C", temp / 1000.0);
  else
    snprintf(lines[2], sizeof lines[2], "CPU temp: unavailable");
  if (f)
    fclose(f);

  bool changed = false;
  for (unsigned int i = 0; i < 3; i++) {
    if (strcmp(rp->lines[i], lines[i]) != 0) {
      strcpy(rp->lines[i], lines[i]);
      changed = true;
    }
  }
  return changed;
}

void draw_info_panel(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                     gpointer user_data) {
  (void)area;
  InfoPanel *rp = *(InfoPanel **)user_data;
  assert(NULL != rp);
  if (!begin_panel_draw(cr, &rp->base, width, height))
    return;

  const double margin_x = width * 0.06;
  const double margin_y = height * 0.08;
  const double row_height = (height - 2 * margin_y) / 3.0;
  const double available_width = width - 2 * margin_x;
  double font_size = row_height * 0.55;
  cairo_text_extents_t ext;
  cairo_font_extents_t font;

  /* Fit all three lines using a common, undistorted font size. */
  for (unsigned int i = 0; i < 3; i++) {
    set_label_font(cr, font_size);
    cairo_text_extents(cr, rp->lines[i], &ext);
    if (ext.width > available_width)
      font_size *= available_width / ext.width;
  }
  set_label_font(cr, font_size);
  cairo_font_extents(cr, &font);
  if (font.ascent + font.descent > row_height) {
    font_size *= row_height / (font.ascent + font.descent);
    set_label_font(cr, font_size);
    cairo_font_extents(cr, &font);
  }

  set_rgba(cr, panel_theme_rgb(&rp->base, COLOR_FOREGROUND), 1.0);
  for (unsigned int i = 0; i < 3; i++) {
    const double y = margin_y + (i + 0.5) * row_height
                     + (font.ascent - font.descent) / 2.0;
    draw_ink_aligned_text(cr, margin_x, y, rp->lines[i], false);
  }
  cairo_restore(cr);
}

static const struct PanelVTable info_vtable = {
    .draw = draw_info_panel,
    .update = info_update,
};

Panel *create_info_panel(void) {
  InfoPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &info_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
