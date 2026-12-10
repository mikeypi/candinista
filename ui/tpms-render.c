#include "tpms-render.h"
#include "theme-style.h"
#include "cairo-misc.h"
#include "units.h"
#include <stdio.h>

void draw_tpms_car(cairo_t *cr, double w, double h, const TPMSPanel *rp) {
  const bool analog = rp->base.theme == DISPLAY_ANALOG_1970S;
  const bool vfd = rp->base.theme == DISPLAY_JAPANESE_VFD;
  const unsigned int foreground = vfd_color(&rp->base, rp->base.foreground_color, VALID);
  const unsigned int body = analog ? ANALOG_CAR_BODY : vfd ? VFD_INACTIVE : foreground;
  const unsigned int outline = analog ? ANALOG_CAR_OUTLINE : foreground;
  const unsigned int detail = analog ? ANALOG_DETAIL_OUTLINE : foreground;
  const unsigned int background = analog ? ANALOG_BACKGROUND : vfd ? VFD_BACKGROUND : rp->base.background_color;
  const unsigned int warning = analog ? ANALOG_TIRE_WARNING_OUTLINE : vfd ? VFD_WARNING : 0xff0000u;
  cairo_save(cr);
  cairo_translate(cr,w/2,h/2);
  double scale = MIN(w*0.26/(82*1.15),h*0.72/170);
  cairo_scale(cr,scale,scale);
  /* FD RX-7 plan view, front at the top. Coordinates are symmetric
   * about the longitudinal axis; keep the outline readable at small sizes. */
  cairo_set_line_width(cr,1.2);
  cairo_set_line_join(cr,CAIRO_LINE_JOIN_ROUND);
  cairo_move_to(cr,0,-83);
  cairo_curve_to(cr,-12,-83,-24,-81,-28,-75);
  cairo_curve_to(cr,-33,-65,-33,-48,-31,-35);
  cairo_curve_to(cr,-30,-16,-30,5,-32,23);
  cairo_curve_to(cr,-35,43,-35,65,-29,74);
  cairo_curve_to(cr,-24,81,-12,83,0,83);
  cairo_curve_to(cr,12,83,24,81,29,74);
  cairo_curve_to(cr,35,65,35,43,32,23);
  cairo_curve_to(cr,30,5,30,-16,31,-35);
  cairo_curve_to(cr,33,-48,33,-65,28,-75);
  cairo_curve_to(cr,24,-81,12,-83,0,-83);
  cairo_close_path(cr);
  set_rgba(cr,body,analog || vfd ? 1 : 0.18); cairo_fill_preserve(cr);
  set_rgba(cr,outline,1); cairo_stroke(cr);

  /* Swept windshield and rounded rear hatch glass. */
  cairo_move_to(cr,-25,-27);
  cairo_curve_to(cr,-18,-39,18,-39,25,-27);
  cairo_line_to(cr,19,-9);
  cairo_curve_to(cr,8,-13,-8,-13,-19,-9);
  cairo_close_path(cr);
  cairo_move_to(cr,-20,29);
  cairo_curve_to(cr,-27,34,-27,51,-18,63);
  cairo_curve_to(cr,-10,73,10,73,18,63);
  cairo_curve_to(cr,27,51,27,34,20,29);
  cairo_curve_to(cr,10,26,-10,26,-20,29);
  cairo_close_path(cr);
  for (int side=-1;side<=1;side+=2) {
    cairo_move_to(cr,side*26,-24);
    cairo_curve_to(cr,side*23,-9,side*20,8,side*23,20);
    cairo_curve_to(cr,side*25,26,side*29,24,side*29,17);
    cairo_line_to(cr,side*29,-20);
    cairo_close_path(cr);
  }
  set_rgba(cr,background,1); cairo_fill_preserve(cr);
  set_rgba(cr,detail,1); cairo_stroke(cr);

  /* Pop-up headlight covers, mirrors and rear spoiler. */
  for (int side=-1;side<=1;side+=2) {
    cairo_move_to(cr,side*15,-74);
    cairo_line_to(cr,side*25,-72);
    cairo_line_to(cr,side*26,-62);
    cairo_curve_to(cr,side*26,-60,side*15,-60,side*15,-62);
    cairo_close_path(cr);
    set_rgba(cr,detail,1); cairo_stroke(cr);
    cairo_move_to(cr,side*29,-25);
    cairo_curve_to(cr,side*38,-31,side*39,-26,side*34,-20);
    cairo_line_to(cr,side*29,-20);
    cairo_close_path(cr);
    set_rgba(cr,body,analog || vfd ? 1 : 0.18); cairo_fill_preserve(cr);
    set_rgba(cr,detail,1); cairo_stroke(cr);
  }
  cairo_move_to(cr,-27,72);
  cairo_curve_to(cr,-10,76,10,76,27,72);
  cairo_stroke(cr);
  /* Tire outlines double as warning indicators; unavailable is distinct. */
  cairo_set_line_width(cr,1.5);
  for (int i=0;i<4;i++) {
    const TPMSSample *sample = &rp->samples[i];
    bool warn = sample->available && (sample->state == TIMEOUT ||
        sample->color != rp->base.foreground_color ||
        (sample->leak_available && sample->leak == 1));
    rounded_rectangle(cr,i%2 ? 30 : -41,i<2 ? -58 : 38,24,11,2);
    set_rgba(cr,warn ? (analog ? ANALOG_TIRE_WARNING_FILL : warning) : (analog ? ANALOG_TIRE_FILL : background),1); cairo_fill_preserve(cr);
    set_rgba(cr,warn ? warning : sample->available ? detail : (analog ? ANALOG_TIRE_STALE_OUTLINE : detail), warn || sample->available || analog ? 1 : 0.35);
    cairo_stroke(cr);
  }
  cairo_restore(cr);
}


static const char *const panel_names[] = {"LF", "RF", "LR", "RR"};
static const int tire_label_size = DEFAULT_LABEL_FONT_SIZE * 85 / 100;

typedef struct {
  double fit, y, label_height, value_x, unit_x, baseline, pitch, status_y, pressure_size;
} TPMSLayout;

static bool measure_tpms_layout(cairo_t *cr, double qw, double qh, const Panel *panel,
                                TPMSLayout *layout) {
  const double margin = 8.0, gap = 5.0, label_gap = 8.0;
  /* Reserve the same space for both unit systems and all samples. */
  static const char *const reference_values[] = {"888", "-88", "-888"};
  static const char *const reference_units[] = {"psi", "kPa", "°F", "°C"};
  cairo_text_extents_t ext;
  double max_label_width = 0, max_label_height = 0;
  double value_width = 0, unit_width = 0, ascent = 0, descent = 0;
  theme_font(cr, panel, tire_label_size, false);
  for (int i = 0; i < 4; i++) {
    cairo_text_extents(cr, panel_names[i], &ext);
    if (ext.width > max_label_width) max_label_width = ext.width;
    if (ext.height > max_label_height) max_label_height = ext.height;
  }
  const double pressure_size = (DEFAULT_VALUE_FONT_SIZE - 30) *
      (panel->theme == DISPLAY_ANALOG_1970S ? 1.44 : 1.2);
  theme_font(cr, panel, pressure_size, true);
  for (int i = 0; i < 3; i++) {
    cairo_text_extents(cr, reference_values[i], &ext);
    if (ext.width > value_width) value_width = ext.width;
    if (-ext.y_bearing > ascent) ascent = -ext.y_bearing;
    if (ext.y_bearing + ext.height > descent)
      descent = ext.y_bearing + ext.height;
  }
  theme_font(cr, panel, DEFAULT_LABEL_FONT_SIZE - 15, false);
  for (int i = 0; i < 4; i++) {
    cairo_text_extents(cr, reference_units[i], &ext);
    if (ext.width > unit_width) unit_width = ext.width;
    if (-ext.y_bearing > ascent) ascent = -ext.y_bearing;
    if (ext.y_bearing + ext.height > descent)
      descent = ext.y_bearing + ext.height;
  }
  const double reading_width = value_width + gap + unit_width;
  double group_width = reading_width > max_label_width ? reading_width : max_label_width;
  theme_font(cr, panel, DEFAULT_LABEL_FONT_SIZE - 15, false);
  cairo_text_extents(cr, "255.0 V  |  Unknown", &ext);
  if (ext.width > group_width) group_width = ext.width;
  cairo_font_extents_t footer;
  cairo_font_extents(cr, &footer);
  const double pitch = ascent + descent + gap;
  const double group_height = max_label_height + label_gap + pitch + ascent + descent + gap + footer.ascent + footer.descent;
  double fit = (qw - 2 * margin) / group_width;
  double vertical_fit = (qh - 2 * margin) / group_height;
  if (vertical_fit < fit) fit = vertical_fit;
  if (fit <= 0) return false;
  /* Avoid excessively large type in unusually elongated quadrants. */
  if (fit > 1.35) fit = 1.35;

  /* Use spare vertical space to separate the label from the readings.
   * Work in nominal coordinates after accounting for the fitted scale. */
  const double spare_height = (qh - 2 * margin) / fit - group_height;
  const double extra_gap = spare_height > 0 ? spare_height * 0.10 : 0;
  const double y = -(group_height + extra_gap) / 2;
  const double value_x = -reading_width / 2 + value_width;
  const double unit_x = value_x + gap;
  const double baseline = y + max_label_height + label_gap + extra_gap + ascent;

  *layout = (TPMSLayout){fit, y, max_label_height, value_x, unit_x,
                         baseline, pitch, baseline + pitch + descent + gap + footer.ascent, pressure_size};
  return true;
}

static void draw_tpms_sub_panel(cairo_t *cr, const TPMSPanel *rp,
                                int panel_number, bool top, bool right,
                                double w, double h, const TPMSLayout *layout) {
  const TPMSSample *sample = &rp->samples[panel_number];
  const double qw = w * 0.39, qh = h / 2;
  const double cx = right ? w-qw/2 : qw/2;
  const double cy = (top ? 0.5 : 1.5) * qh;
  const char *label = panel_names[panel_number];
  cairo_text_extents_t ext;
  cairo_save(cr);
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, layout->fit, layout->fit);
  set_rgba(cr, vfd_color(&rp->base, rp->base.foreground_color, VALID), 1.0);
  theme_font(cr, &rp->base, tire_label_size, false);
  cairo_text_extents(cr, label, &ext);
  draw_ink_aligned_text(cr, -ext.width / 2,
      layout->y + (layout->label_height - ext.height) / 2 - ext.y_bearing,
      label, false);
  if (!sample->available) {
    cairo_restore(cr);
    return;
  }
  const char *units[] = {str_from_unit_enum(rp->pressure_units),
                         str_from_unit_enum(rp->temperature_units)};
  char values[2][80];
  snprintf(values[0], sizeof values[0], "%.0f", sample->pressure);
  snprintf(values[1], sizeof values[1], "%.0f", sample->temperature);
  set_rgba(cr, vfd_color(&rp->base, sample->color, sample->state), 1.0);
  for (int i = 0; i < 2; i++) {
    theme_font(cr, &rp->base, i == 0 ? layout->pressure_size : DEFAULT_VALUE_FONT_SIZE - 30, true);
    draw_ink_aligned_text(cr, layout->value_x, layout->baseline + i * layout->pitch, values[i], true);
  }
  theme_font(cr, &rp->base, DEFAULT_LABEL_FONT_SIZE - 15, false);
  for (int i = 0; i < 2; i++)
    draw_ink_aligned_text(cr, layout->unit_x, layout->baseline + i * layout->pitch, units[i], false);
  char battery[80];
  snprintf(battery, sizeof battery, "%.1f V", sample->battery_voltage);
  theme_font(cr, &rp->base, DEFAULT_LABEL_FONT_SIZE - 15, false);
  const char *status = !sample->leak_available ? "No Data" : sample->leak == 0 ? "Normal" : sample->leak == 1 ? "LEAK" : "Unknown";
  cairo_text_extents_t separator_ext;
  cairo_text_extents(cr, "|", &separator_ext);
  const double gap = 5.0;
  /* Fixed footer slots prevent status changes from shifting the battery. */
  cairo_text_extents_t battery_ref, status_ref;
  cairo_text_extents(cr, "255.0 V", &battery_ref);
  cairo_text_extents(cr, "Unknown", &status_ref);
  double left = -(battery_ref.width + status_ref.width + separator_ext.width + 2*gap)/2;
  const bool normal = sample->state == VALID && sample->color == rp->base.foreground_color && sample->leak_available && sample->leak == 0;
  const double footer_alpha = normal ? 0.65 : 1.0;
  set_rgba(cr, vfd_color(&rp->base, sample->color, sample->state), footer_alpha);
  draw_ink_aligned_text(cr, left + battery_ref.width, layout->status_y, battery, true);
  left += battery_ref.width + gap;
  draw_ink_aligned_text(cr, left, layout->status_y, "|", false);
  left += separator_ext.width + gap;
  set_rgba(cr, sample->leak_available && sample->leak == 1 ? (rp->base.theme == DISPLAY_JAPANESE_VFD ? VFD_WARNING : 0xff0000) : vfd_color(&rp->base, rp->base.foreground_color, VALID), footer_alpha);
  draw_ink_aligned_text(cr, left, layout->status_y, status, false);
  cairo_restore(cr);
}

void draw_shared_tpms(cairo_t *cr, const TPMSPanel *rp, double w, double h) {
  TPMSLayout layout;
  if (measure_tpms_layout(cr, w*0.39, h/2-12, &rp->base, &layout)) {
    for (int i = 0; i < 4; i++)
      draw_tpms_sub_panel(cr, rp, i, i < 2, i % 2 != 0, w, h, &layout);
  }
}
