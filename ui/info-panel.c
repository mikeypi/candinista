#define XOFFSET 0
#define YOFFSET 40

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
  draw_panel_background(cr, &rp->base, width, height);
  draw_panel_border(cr, &rp->base, width, height);
  set_label_font(cr, DEFAULT_LABEL_FONT_SIZE - 12);
  set_rgba(cr, rp->base.foreground_color, 1.0);
  for (unsigned int i = 0; i < 3; i++)
    draw_text(cr, 20 + XOFFSET, 5 + YOFFSET + 23 * i, rp->lines[i], TEXT_LEFT);
}

void print_info_panel(FILE *fp, const Panel *g) {
  const InfoPanel *p = (const InfoPanel *)g;
  fprintf(fp, "    units: \"%s\"\n", str_from_unit_enum(p->units));
}

static bool info_set_parameter(Panel *p, const char *key, const char *value) {
  InfoPanel *lg = (InfoPanel *)p;
  if (strcmp(key, "units") == 0) {
    lg->units = enum_from_unit_str(value);
    return true;
  }
  return false;
}

static const struct PanelVTable info_vtable = {
    .set_parameter = info_set_parameter,
    .draw = draw_info_panel,
    .update = info_update,
    .print = (void (*)(FILE *, const Panel *))print_info_panel,
};

Panel *create_info_panel(void) {
  InfoPanel *lg = calloc(1, sizeof *lg);
  if (!lg)
    return NULL;
  lg->base.vtable = &info_vtable;
  lg->units = FAHRENHEIT; /* preserve previous zero-initialized default */
  return &lg->base;
}
