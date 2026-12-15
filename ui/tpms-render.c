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
  const unsigned int background = analog ? ANALOG_BACKGROUND : vfd ? VFD_BACKGROUND : (unsigned int)rp->base.background_color;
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
  /* Clip tires to the exterior of the silhouette, including in Classic
   * where the body fill is translucent. Draw the body outline afterward. */
  cairo_path_t *body_path = cairo_copy_path(cr);
  cairo_save(cr);
  cairo_rectangle(cr,-50,-90,100,180);
  cairo_set_fill_rule(cr,CAIRO_FILL_RULE_EVEN_ODD);
  cairo_clip(cr);
  /* Tire outlines double as warning indicators; unavailable is distinct. */
  cairo_set_line_width(cr,1.5);
  for (int i=0;i<4;i++) {
    const TPMSSample *sample = &rp->samples[i];
    bool warn = sample->available && (sample->state == TIMEOUT ||
        sample->color != rp->base.foreground_color ||
        (sample->leak_available && sample->leak == 1));
    /* Extend inward beneath the body; the exterior clip hides the inner edge. */
    rounded_rectangle(cr,i%2 ? 25 : -41,i<2 ? -58 : 38,24,16,2);
    set_rgba(cr,warn ? (analog ? ANALOG_TIRE_WARNING_FILL : warning) : (analog ? ANALOG_TIRE_FILL : background),1); cairo_fill_preserve(cr);
    set_rgba(cr,warn ? warning : sample->available ? detail : (analog ? ANALOG_TIRE_STALE_OUTLINE : detail), warn || sample->available || analog ? 1 : 0.35);
    cairo_stroke(cr);
  }
  cairo_restore(cr);
  cairo_append_path(cr,body_path);
  cairo_path_destroy(body_path);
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
  cairo_restore(cr);
}


typedef struct {
  double fit, baseline, pitch, status_y, pressure_size;
} TPMSLayout;

static bool measure_tpms_layout(cairo_t *cr, double qw, double qh, const Panel *panel,
                                TPMSLayout *layout) {
  const double margin = 8.0, gap = 5.0;
  /* Reserve the same space for both unit systems and all samples. */
  static const char *const reference_values[] = {"888", "-88", "-888"};
  static const char *const reference_units[] = {"psi", "kPa", "°F", "°C"};
  cairo_text_extents_t ext;
  double value_width = 0, unit_width = 0, ascent = 0, descent = 0;
  const double pressure_size = (DEFAULT_VALUE_FONT_SIZE - 30) *
      (panel->theme == DISPLAY_ANALOG_1970S ? 1.58 : 1.32);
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
  double group_width = reading_width;
  theme_font(cr, panel, DEFAULT_LABEL_FONT_SIZE - 15, false);
  cairo_text_extents(cr, "255.0 V  |  Unknown", &ext);
  if (ext.width > group_width) group_width = ext.width;
  cairo_font_extents_t footer;
  cairo_font_extents(cr, &footer);
  const double pitch = ascent + descent + gap;
  const double group_height = pitch + ascent + descent + gap + footer.ascent + footer.descent;
  double fit = (qw - 2 * margin) / group_width;
  double vertical_fit = (qh - 2 * margin) / group_height;
  if (vertical_fit < fit) fit = vertical_fit;
  if (fit <= 0) return false;
  /* Avoid excessively large type in unusually elongated quadrants. */
  if (fit > 1.35) fit = 1.35;

  const double baseline = -group_height / 2 + ascent;
  *layout = (TPMSLayout){fit, baseline, pitch,
                         baseline + pitch + descent + gap + footer.ascent, pressure_size};
  return true;
}

static void draw_tpms_sub_panel(cairo_t *cr, const TPMSPanel *rp,
                                int panel_number, bool top, bool right,
                                double w, double h, const TPMSLayout *layout) {
  const TPMSSample *sample = &rp->samples[panel_number];
  const double qw = w * 0.39, qh = h / 2;
  const double cx = right ? w-qw/2-0.025*w : qw/2+0.025*w;
  const double cy = (top ? 0.5 : 1.5) * qh;
  cairo_save(cr);
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, layout->fit, layout->fit);
  if (!sample->available) {
    cairo_restore(cr);
    return;
  }
  const char *units[] = {str_from_unit_enum(rp->pressure_units),
                         str_from_unit_enum(rp->temperature_units)};
  char values[2][80];
  if (isfinite(sample->pressure)) snprintf(values[0], sizeof values[0], "%.0f", sample->pressure);
  else snprintf(values[0], sizeof values[0], "---");
  if (isfinite(sample->temperature)) snprintf(values[1], sizeof values[1], "%.0f", sample->temperature);
  else snprintf(values[1], sizeof values[1], "---");
  set_rgba(cr, vfd_color(&rp->base, sample->color, sample->state), 1.0);
  for (int i = 0; i < 2; i++) {
    cairo_text_extents_t value_ext, unit_ext;
    double size = i == 0 ? layout->pressure_size : DEFAULT_VALUE_FONT_SIZE - 30;
    theme_font(cr, &rp->base, DEFAULT_LABEL_FONT_SIZE - 15, false);
    cairo_text_extents(cr, units[i], &unit_ext);
    theme_font(cr, &rp->base, size, true);
    cairo_text_extents(cr, values[i], &value_ext);
    double left = -(value_ext.width + 5.0 + unit_ext.width) / 2;
    double y = layout->baseline + i * layout->pitch;
    draw_ink_aligned_text(cr, left, y, values[i], false);
    theme_font(cr, &rp->base, DEFAULT_LABEL_FONT_SIZE - 15, false);
    draw_ink_aligned_text(cr, left + value_ext.width + 5.0, y, units[i], false);
  }
  char battery[80];
  if (isfinite(sample->battery_voltage)) snprintf(battery, sizeof battery, "%.1f V", sample->battery_voltage);
  else snprintf(battery, sizeof battery, "--- V");
  theme_font(cr, &rp->base, DEFAULT_LABEL_FONT_SIZE - 15, false);
  const char *status = !sample->leak_available ? "No Data" : sample->leak == 0 ? "Normal" : sample->leak == 1 ? "LEAK" : "Unknown";
  cairo_text_extents_t separator_ext;
  cairo_text_extents(cr, "|", &separator_ext);
  const double gap = 5.0;
  /* Center the visible footer as a group. */
  cairo_text_extents_t battery_ref, status_ref;
  cairo_text_extents(cr, battery, &battery_ref);
  cairo_text_extents(cr, status, &status_ref);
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
