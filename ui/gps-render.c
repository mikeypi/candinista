#include "gps-render.h"
#include "cairo-misc.h"
#include <stdio.h>
#include <math.h>
#include <string.h>

#define ECUMASTERS_SAT_COUNT_REGISTER 4
#define ECUMASTERS_GPS_STATUS_REGISTER 5

/* DSEG gives hyphens a digit-sized advance. Tighten the ink gaps
 * on either side of a hyphen, without changing other glyph spacing.
 * Use the same layout for measurement and right-aligned drawing. */
static double gps_digital_text(cairo_t *cr, bool analog, const char *text,
                               double right, double y, bool draw) {
  if (analog || !strchr(text, '-')) {
    cairo_text_extents_t ext;
    cairo_text_extents(cr, text, &ext);
    if (draw) draw_ink_aligned_text(cr, right, y, text, true);
    return ext.width;
  }
  double origins[strlen(text)];
  double pen = 0.0, left = 0.0, end = 0.0, previous_end = 0.0;
  cairo_matrix_t matrix;
  cairo_get_font_matrix(cr, &matrix);
  const double hyphen_gap = matrix.xx * 0.055;
  size_t n = strlen(text);
  for (size_t i = 0; i < n; i++) {
    char glyph[] = {text[i], '\0'};
    cairo_text_extents_t ext;
    cairo_text_extents(cr, glyph, &ext);
    if (i && (text[i] == '-' || text[i - 1] == '-') &&
        text[i] != ' ' && text[i - 1] != ' ')
      pen = previous_end + hyphen_gap - ext.x_bearing;
    origins[i] = pen;
    if (ext.width > 0.0) {
      double ink_left = pen + ext.x_bearing;
      previous_end = ink_left + ext.width;
      if (i == 0 || ink_left < left) left = ink_left;
      if (previous_end > end) end = previous_end;
    }
    pen += ext.x_advance;
  }
  if (draw) {
    for (size_t i = 0; i < n; i++) {
      char glyph[] = {text[i], '\0'};
      cairo_move_to(cr, right - end + origins[i], y);
      cairo_show_text(cr, glyph);
    }
  }
  return end - left;
}

void draw_shared_gps(cairo_t *cr, const GPSPanel *rp, int width, int height, bool analog) {

  static const unsigned int indices[] = {0, 1, 2, 6, 7, 3, 8, 9, 10, 4, 5};
  static const char *const labels[] = {"lat", "long", "speed", "h-motion",
      "v-motion", "alt", "x-accel", "y-accel", "z-accel", "sat count", "Status"};
  /* Use one column in narrow panels and two in wider panels. */
  const int columns = width >= height * 0.85 ? 2 : 1;
  const int rows = columns == 2 ? 6 : 11;
  const double column_width = (double)width / columns;
  const double top_margin = height * 0.035;
  const double row_height = (height - top_margin) / (rows + 1);
  const double margin = column_width * 0.035;
  const double value_right = column_width * 0.50;
  const double label_left = column_width * 0.53;
  const double value_width = value_right - margin;
  const double label_width = column_width - margin - label_left;
  double value_size = row_height * 0.82;
  double label_size = row_height * 0.65;
  cairo_text_extents_t ext;
  char values[11][80];

  /* Measure actual readings and labels before drawing, keeping a common
   * font size across rows and preventing long readings from overlapping. */
  for (unsigned int i = 0; i < 11; i++) {
    const PanelValue *sample = &rp->samples[indices[i]];
    values[i][0] = '\0';
    if (indices[i] == ECUMASTERS_GPS_STATUS_REGISTER) {
      const char *status = !sample->available || sample->state != VALID ? "No Data" :
          sample->value == 1 ? "No Fix" : sample->value == 3 ? "GPS-2D" :
          sample->value == 4 ? "GPS-3D" : "Unknown";
      snprintf(values[i], sizeof values[i], "%s", status);
    } else if (!sample->available && (sample->state == INVALID || sample->state == TIMEOUT)) {
      snprintf(values[i], sizeof values[i], "---");
    } else if (sample->available) {
      snprintf(values[i], sizeof values[i],
               indices[i] == ECUMASTERS_SAT_COUNT_REGISTER ? "%.0f" : "%.1f",
               indices[i] == ECUMASTERS_SAT_COUNT_REGISTER ?
                   (double)(int)sample->value : sample->value);
      theme_font(cr, &rp->base, value_size, true);
      double ink_width = gps_digital_text(cr, analog, values[i], 0, 0, false);
      if (ink_width > value_width)
        value_size *= value_width / ink_width;
    }
    theme_font(cr, &rp->base, label_size, false);
    cairo_text_extents(cr, labels[i], &ext);
    if (ext.width > label_width)
      label_size *= label_width / ext.width;
  }

  for (unsigned int i = 0; i < 11; i++) {
    const int column = columns == 2 && i >= 6 ? 1 : 0;
    const int row = column ? i - 6 : i;
    const double x = column * (column_width - margin);
    const double y = top_margin + (row + 0.72) * row_height;
    if (values[i][0]) {
      if (indices[i] == ECUMASTERS_GPS_STATUS_REGISTER) {
        theme_font(cr, &rp->base, label_size, false);
        cairo_text_extents(cr, values[i], &ext);
        if (ext.width > value_width) theme_font(cr, &rp->base, label_size * value_width / ext.width, false);
        const PanelValue *status = &rp->samples[indices[i]];
        bool fix = status->available && status->state == VALID &&
                   (status->value == 3 || status->value == 4);
        set_rgba(cr, panel_theme_rgb(&rp->base, fix ? COLOR_FOREGROUND : COLOR_UNAVAILABLE), 1.0);
      } else {
        theme_font(cr, &rp->base, value_size, true);
        set_rgba(cr, panel_theme_rgb(&rp->base, rp->samples[indices[i]].color_role), 1.0);
      }
      if (indices[i] == ECUMASTERS_GPS_STATUS_REGISTER)
        draw_ink_aligned_text(cr, x + value_right, y, values[i], true);
      else
        gps_digital_text(cr, analog, values[i], x + value_right, y, true);
    }
    theme_font(cr, &rp->base, label_size, false);
    set_rgba(cr, theme_foreground(&rp->base), 1.0);
    draw_ink_aligned_text(cr, x + label_left, y, labels[i], false);
  }

  if (rp->time_available) {
    double time_size = row_height * 0.72;
    theme_font(cr, &rp->base, time_size, true);
    double ink_width = gps_digital_text(cr, analog, rp->local_time, 0, 0, false);
    if (ink_width > width * 0.9)
      theme_font(cr, &rp->base, time_size * width * 0.9 / ink_width, true);
    set_rgba(cr, panel_theme_rgb(&rp->base, rp->groups[4].state == VALID ? COLOR_FOREGROUND : COLOR_UNAVAILABLE), 1.0);
    gps_digital_text(cr, analog, rp->local_time, width * 0.95,
                     top_margin + (rows + 0.72) * row_height, true);
  }

  cairo_stroke(cr);
}

/* Driving display: use only current, finite samples. */
static bool driving_valid(const PanelValue *s) {
  return s->available && s->state == VALID && isfinite(s->value);
}

static void driving_text(cairo_t *cr, const Panel *p, double x, double y,
                         double size, double max_width, const char *text,
                         bool numeric, unsigned int color, double alpha) {
  cairo_text_extents_t ext;
  theme_font(cr, p, size, numeric);
  cairo_text_extents(cr, text, &ext);
  if (ext.width > max_width)
    theme_font(cr, p, size * max_width / ext.width, numeric);
  set_rgba(cr, color, alpha);
  draw_text(cr, x, y, text, TEXT_CENTER);
}

void draw_driving_gps(cairo_t *cr, const GPSPanel *rp, int width, int height) {
  const Panel *p = &rp->base;
  const PanelValue *s = rp->samples;
  const bool metric = rp->units == KPH;
  const unsigned int fg = theme_foreground(p);
  const unsigned int unavailable = panel_theme_rgb(p, COLOR_UNAVAILABLE);
  const unsigned int warn = panel_theme_rgb(p, COLOR_HIGH_WARNING);
  const bool fix = driving_valid(&s[5]) && (s[5].value == 3 || s[5].value == 4);
  const bool fix3 = fix && s[5].value == 4;
  const bool speed = fix && driving_valid(&s[2]) && s[2].value >= 0;
  const bool heading = speed && s[2].value >= 5 && driving_valid(&s[6]) &&
                       s[6].value >= 0 && s[6].value <= 360;
  char buf[64];
  if (!cairo_scale_to_fit(cr, width, height, 360, 300)) return;
  driving_text(cr,p,180,25,15,320,"GPS SPEED",false,fg,.95);
  if (speed) snprintf(buf,sizeof buf,"%.0f",convert_units(s[2].value,metric?KPH:MPH));
  else strcpy(buf,"---");
  driving_text(cr,p,180,110,72,310,buf,speed,speed ? fg : unavailable,1);
  driving_text(cr,p,180,132,16,320,metric?"km/h":"mph",false,fg,.8);
  set_rgba(cr,fg,.35); cairo_set_line_width(cr,1);
  cairo_move_to(cr,20,146); cairo_line_to(cr,340,146);
  cairo_move_to(cr,20,240); cairo_line_to(cr,340,240); cairo_stroke(cr);
  if (heading || (speed && s[2].value < 5)) {
    static const char *const directions[] = {"N","NE","E","SE","S","SW","W","NW"};
    double course = heading ? fmod(s[6].value,360.0) : 0;
    int center = (int)floor(course/5);
    for (int i=center-15;i<=center+15;i++) {
      double x=180+(i*5-course)*2.0;
      if (x<20 || x>340) continue;
      int tick=(i%72+72)%72;
      bool major=tick%9==0;
      set_rgba(cr,fg,heading ? (major?.9:.4) : .18);
      cairo_move_to(cr,x,184); cairo_line_to(cr,x,major?197:190); cairo_stroke(cr);
      if (major) driving_text(cr,p,x,174,14,42,heading ? directions[tick/9] : "",false,fg,1);
    }
    set_rgba(cr,fg,heading?1:.25); cairo_move_to(cr,180,199); cairo_line_to(cr,173,208);
    cairo_line_to(cr,187,208); cairo_close_path(cr); cairo_fill(cr);
    snprintf(buf,sizeof buf,"%03d deg",(int)round(course)%360);
    driving_text(cr,p,180,229,16,300,heading?buf:"STATIONARY",false,fg,heading?1:.65);
  } else {
    driving_text(cr,p,180,193,16,320,fix?"COURSE UNAVAILABLE":"NO GPS FIX",false,fix?unavailable:warn,fix?.65:1);
  }
  driving_text(cr,p,65,258,11,100,"ELEVATION",false,fg,.9);
  if (fix3 && driving_valid(&s[3])) snprintf(buf,sizeof buf,"%.0f %s",convert_units(s[3].value,metric?METER:FOOT),metric?"m":"ft");
  else strcpy(buf,"---");
  driving_text(cr,p,65,281,19,104,buf,false,fix3 && driving_valid(&s[3]) ? fg : unavailable,1);
  driving_text(cr,p,180,258,11,100,"UTC",false,fg,.9);
  driving_text(cr,p,180,281,19,104,fix && rp->time_available && rp->groups[4].state==VALID?rp->utc_time:"--:--",false,fix && rp->time_available && rp->groups[4].state==VALID ? fg : unavailable,1);
  driving_text(cr,p,295,258,11,100,"SATELLITES",false,fg,.9);
  if (driving_valid(&s[4]) && s[4].value>=0) snprintf(buf,sizeof buf,"%.0f SAT / %s",s[4].value,fix3?"3D":fix?"2D":"--");
  else strcpy(buf,"---");
  driving_text(cr,p,295,281,19,104,buf,false,fix?fg:warn,1);
}
