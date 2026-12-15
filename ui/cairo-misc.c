#include "theme-style.h"
#include "theme.h"
#include "cairo-misc.h"
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

void set_rgba(cairo_t *cr, unsigned int color, double alpha) {
  unsigned int red = (color >> 16) & 0xff;
  unsigned int green = (color >> 8) & 0xff;
  unsigned int blue = (color) & 0xff;

  cairo_set_source_rgba(cr, (double)red / 255.0, (double)green / 255.0,
                        (double)blue / 255.0, alpha);
}

void draw_text(cairo_t *cr, double x, double y, const char *text,
               TextAlignment alignment) {
  cairo_text_extents_t extents;
  if (alignment != TEXT_LEFT) {
    cairo_text_extents(cr, text, &extents);
    x -= alignment == TEXT_CENTER ? extents.width / 2.0 : extents.width;
  }
  cairo_move_to(cr, x, y);
  cairo_show_text(cr, text);
}

void set_label_font(cairo_t *cr, double size) {
  cairo_select_font_face(cr, THEME_DIGITAL_LABEL_FONT, CAIRO_FONT_SLANT_NORMAL,
                         CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(cr, size);
}

static void draw_panel_text(cairo_t *cr, double x, double y,
                            const char *text, double size,
                            TextAlignment alignment, unsigned int color) {
  cairo_save(cr);
  set_label_font(cr, size);
  set_rgba(cr, color, 1.0);
  draw_text(cr, x, y, text, alignment);
  cairo_restore(cr);
}

void draw_label(cairo_t *cr, double x, double y, const char *label,
                unsigned int color) {
  if (label[0] != '\0')
    draw_panel_text(cr, x, y, label, DEFAULT_LABEL_FONT_SIZE, TEXT_LEFT, color);
}

void draw_units(cairo_t *cr, double x, double y, unit_type units,
                unsigned int color) {
  draw_panel_text(cr, x, y, str_from_unit_enum(units),
                  DEFAULT_LABEL_FONT_SIZE - 4, TEXT_RIGHT, color);
}

void draw_scale_value(cairo_t *cr, double x, double y, double value,
                      int max_chars, unsigned int color) {
  char buffer[80];
  snprintf(buffer, sizeof buffer, "%.0f", value);
  double size = DEFAULT_LABEL_FONT_SIZE -
                (strlen(buffer) > (size_t)max_chars ? 12 : 4);
  draw_panel_text(cr, x, y, buffer, size, TEXT_RIGHT, color);
}

void set_digital_font(cairo_t *cr, double size) {
  cairo_select_font_face(cr, THEME_DIGITAL_VALUE_FONT, CAIRO_FONT_SLANT_ITALIC,
                         CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(cr, size);
}

#define BOX_HEIGHT_MARGIN 5
#define BOX_WIDTH_MARGIN 5

typedef struct {
  double left, right, advance, height;
  const char *ghost;
} DigitalField;

static bool measure_digital_field(cairo_t *cr, double x, const char *text,
                                  int digits, DigitalField *field) {
  static const char *const ghosts[] = {"8", "88", "888", "8888", "88888", "888888"};
  cairo_text_extents_t ghost, value;
  if (digits < 1 || digits > 6) {
    fprintf(stderr, "unsupported width %d\n", digits);
    return false;
  }
  field->ghost = ghosts[digits - 1];
  cairo_text_extents(cr, field->ghost, &ghost);
  cairo_text_extents(cr, text, &value);
  double width = value.width < ghost.width ? ghost.x_advance : value.x_advance;
  field->left = x - width / 2.0;
  field->right = x + width / 2.0;
  field->advance = value.x_advance;
  field->height = ghost.height;
  return true;
}

static void draw_field_text(cairo_t *cr, double y, const char *text,
                            const DigitalField *field) {
  cairo_move_to(cr, field->right - field->advance, y);
  cairo_show_text(cr, text);
}

double draw_numeric_field(cairo_t *cr, double x, double y, const char *text,
                                 int digits) {
  DigitalField field;
  if (!measure_digital_field(cr, x, text, digits, &field))
    return -1;
  draw_field_text(cr, y, text, &field);
  return field.right;
}

void draw_digital_value(cairo_t *cr, double x, double y, const char *text,
                        double font_size, int digits, unsigned int color,
                        bool burn_in, bool border) {
  DigitalField field;
  cairo_save(cr);
  set_digital_font(cr, font_size);
  if (measure_digital_field(cr, x, text, digits, &field)) {
    set_rgba(cr, color, 1.0);
    draw_field_text(cr, y, text, &field);
    if (burn_in) {
      set_rgba(cr, color, border ? 0.14 : 0.08);
      cairo_move_to(cr, field.left, y);
      cairo_show_text(cr, field.ghost);
    }
    if (border) {
      set_rgba(cr, color, 1.0);
      rounded_rectangle(cr, field.left - BOX_WIDTH_MARGIN,
                        y - field.height - BOX_HEIGHT_MARGIN,
                        field.height + 2 * BOX_HEIGHT_MARGIN,
                        field.right - field.left + 2 * BOX_WIDTH_MARGIN, 5.0);
      cairo_stroke(cr);
    }
  }
  cairo_restore(cr);
}

void draw_formatted_value(cairo_t *cr, double x, double y, double value,
                          const char *format, double font_size,
                          ValueLayout layout, unsigned int color,
                          bool burn_in, bool border) {
  char buffer[80];
  snprintf(buffer, sizeof buffer, format, value);
  int w = strlen(buffer);
  int digits = w > 3 ? 4 : 3;

  if (layout == VALUE_COMPACT && w > 3) {
    font_size -= 10;
    if (w == 4) {
      digits = strchr(buffer, '.') ? 3 : 4;
    } else {
      if (strchr(buffer, '.'))
        buffer[w - 1] = '\0';
      if (strchr(buffer, '.'))
        buffer[w - 2] = '\0';
      digits = strlen(buffer);
    }
  }

  draw_digital_value(cr, x, y, buffer, font_size, digits, color,
                     burn_in, border);
}

void rounded_rectangle(cairo_t *cr, double x, double y, double height,
                       double width, double radius) {

  double r = radius;

  /* Clamp radius so it doesn't exceed half the size */
  if (r > width / 2)
    r = width / 2;
  if (r > height / 2)
    r = height / 2;

  cairo_new_sub_path(cr);

  /* Top-right corner */
  cairo_arc(cr, x + width - r, y + r, r, -M_PI / 2, 0);

  /* Bottom-right corner */
  cairo_arc(cr, x + width - r, y + height - r, r, 0, M_PI / 2);

  /* Bottom-left corner */
  cairo_arc(cr, x + r, y + height - r, r, M_PI / 2, M_PI);

  /* Top-left corner */
  cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);

  cairo_close_path(cr);
}

bool cairo_scale_to_fit(cairo_t *cr, double width, double height,
                        double logical_width, double logical_height) {
  if (!isfinite(width) || !isfinite(height) ||
      !isfinite(logical_width) || !isfinite(logical_height) ||
      width <= 0 || height <= 0 || logical_width <= 0 || logical_height <= 0)
    return false;

  double scale = fmin(width / logical_width, height / logical_height);
  if (!isfinite(scale) || scale <= 0)
    return false;

  cairo_translate(cr, (width - logical_width * scale) / 2.0,
                  (height - logical_height * scale) / 2.0);
  cairo_scale(cr, scale, scale);
  return true;
}

unsigned int vfd_color(const Panel *p, unsigned int color, register_state state) {
  const ThemeStyle *style = &theme_get(p->theme)->style;
  if (state == TIMEOUT) return color;
  if (style->override_foreground && color == (unsigned int)p->foreground_color)
    return style->foreground;
  if (style->override_warning && color == 0xff0000)
    return style->warning;
  return color;
}

void draw_vfd_segment(cairo_t *cr, double x, double y, double w, double h,
                      unsigned int color, bool active, double glow) {
  if (w <= 0 || h <= 0) return;
  if (active && glow > 0) {
    for (int i = 2; i >= 1; --i) {
      set_rgba(cr, color, glow * (i == 2 ? 0.25 : 0.5));
      cairo_rectangle(cr, x-i, y-i, w+2*i, h+2*i);
      cairo_fill(cr);
    }
  }
  set_rgba(cr, active ? color : VFD_INACTIVE, active ? 1.0 : VFD_INACTIVE_ALPHA);
  cairo_rectangle(cr, x, y, w, h);
  cairo_fill(cr);
}

/* Choose a 1/2/5 decade interval, targeting about five labels. */
int vfd_ticks(double min, double max, double ticks[8]) {
  double raw = (max-min)/5.0;
  if (!isfinite(raw) || raw <= 0) return 0;
  double decade = pow(10, floor(log10(raw)));
  if (!isfinite(decade) || decade <= 0) return 0;
  double ratio = raw/decade;
  double step = decade * (ratio <= 1 ? 1 : ratio <= 2 ? 2 : ratio <= 5 ? 5 : 10);
  if (!isfinite(step) || step <= 0) return 0;
  double first = ceil(min/step);
  int n = 0;
  for (int i = 0; i < 8; ++i) {
    double v = (first+i)*step;
    if (!isfinite(v) || v > max) break;
    if (v >= min && (!n || v > ticks[n-1])) ticks[n++] = v == 0 ? 0 : v;
  }
  return n;
}

void draw_vfd_units(cairo_t *cr, double x, double y, unit_type units, unsigned int color) {
  cairo_save(cr);
  set_label_font(cr, 17);
  set_rgba(cr, color, VFD_SECONDARY_ALPHA);
  draw_text(cr, x, y, str_from_unit_enum(units), TEXT_LEFT);
  cairo_restore(cr);
}

static bool is_styled_gauge(const Panel *p) {
  return (p->type == RADIAL_PRESSURE_PANEL || p->type == RADIAL_TEMPERATURE_PANEL ||
       p->type == LINEAR_PRESSURE_PANEL || p->type == LINEAR_TEMPERATURE_PANEL ||
       p->type == VERTICAL_LINEAR_PRESSURE_PANEL || p->type == VERTICAL_LINEAR_TEMPERATURE_PANEL ||
       p->type == TEXT_PANEL || p->type == GPS_PANEL || p->type == GPS_DRIVING_PANEL || p->type == TPMS_PANEL);
}

void draw_panel_background(cairo_t *cr, const Panel *p, int width, int height) {
  (void)width;
  (void)height;
  const ThemeStyle *style = &theme_get(p->theme)->style;
  bool use_style = style->override_background &&
      (!style->gauge_only_background || is_styled_gauge(p));
  set_rgba(cr, use_style ? style->background : (unsigned int)p->background_color, 1.0);
  cairo_paint(cr);
}

void draw_panel_border(cairo_t *cr, const Panel *p, int width, int height) {
  const ThemeStyle *style = &theme_get(p->theme)->style;
  if (style->suppress_border || !p->border || width <= 10 || height <= 10)
    return;
  cairo_set_line_width(cr, 1.0);
  bool use_style = style->override_border &&
      (!style->gauge_only_background || is_styled_gauge(p));
  set_rgba(cr, use_style ? style->border : (unsigned int)p->foreground_color, 1.0);
  rounded_rectangle(cr, 5.0, 5.0, height - 10, width - 10, 5.0);
  cairo_stroke(cr);
}


bool begin_panel_draw(cairo_t *cr, const Panel *p, int width, int height) {
  if (width <= 0 || height <= 0)
    return false;
  cairo_save(cr);
  draw_panel_background(cr, p, width, height);
  draw_panel_border(cr, p, width, height);
  return true;
}

bool begin_panel_content(cairo_t *cr, int width, int height,
                         double logical_width, double logical_height,
                         bool available) {
  if (available && cairo_scale_to_fit(cr, width, height,
                                     logical_width, logical_height))
    return true;
  cairo_restore(cr);
  return false;
}

void draw_ink_aligned_text(cairo_t *cr, double x, double y,
                           const char *text, bool right_align) {
  cairo_text_extents_t ext;
  cairo_text_extents(cr, text, &ext);
  cairo_move_to(cr, x - ext.x_bearing - (right_align ? ext.width : 0), y);
  cairo_show_text(cr, text);
}

void theme_font(cairo_t *cr, const Panel *p, double size, bool numeric) {
  const ThemeStyle *style = &theme_get(p->theme)->style;
  cairo_select_font_face(cr, numeric ? style->value_font : style->label_font,
                         numeric ? style->value_slant : CAIRO_FONT_SLANT_NORMAL,
                         numeric ? style->value_weight : CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(cr, size);
}
void analog_face(cairo_t *cr, double w, double h) {
  set_rgba(cr, ANALOG_BEZEL, 1); rounded_rectangle(cr, 5, 5, h-10, w-10, 8); cairo_fill(cr);
  set_rgba(cr, ANALOG_FACE, 1); rounded_rectangle(cr, 8, 8, h-16, w-16, 6); cairo_fill(cr);
}

void draw_unavailable_sample(cairo_t *cr, const Panel *p, const char *label,
                             int width, int height, register_state state) {
  if (state != INVALID && state != TIMEOUT) return;
  double size = fmin(width, height);
  set_rgba(cr, p->foreground_color, 1);
  theme_font(cr, p, size * 0.10, false);
  draw_text(cr, width / 2.0, height * 0.25, label, TEXT_CENTER);
  theme_font(cr, p, size * 0.22, true);
  draw_text(cr, width / 2.0, height * 0.55, "---", TEXT_CENTER);
  theme_font(cr, p, size * 0.08, false);
  draw_text(cr, width / 2.0, height * 0.75,
            state == INVALID ? "INVALID" : "TIMEOUT", TEXT_CENTER);
}
