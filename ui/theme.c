#include "theme.h"
#include "theme-style.h"
#include "radial-render.h"
#include "linear-render.h"
#include "gps-render.h"
#include "tpms-render.h"

static const ThemeVTable classic_theme = {
  .style = {
    .label_font = THEME_DIGITAL_LABEL_FONT,
    .value_font = THEME_DIGITAL_VALUE_FONT,
    .value_slant = CAIRO_FONT_SLANT_ITALIC,
    .value_weight = CAIRO_FONT_WEIGHT_NORMAL,
  },
    .draw_radial = draw_classic_radial,
    .draw_linear = draw_classic_linear,
    .draw_gps_driving = draw_driving_gps,
    .draw_gps = draw_classic_gps,
    .draw_tpms = draw_classic_tpms,
};

static const ThemeVTable vfd_theme = {
  .style = {
    .label_font = THEME_DIGITAL_LABEL_FONT,
    .value_font = THEME_DIGITAL_VALUE_FONT,
    .value_slant = CAIRO_FONT_SLANT_ITALIC,
    .value_weight = CAIRO_FONT_WEIGHT_NORMAL,
    .override_background = true, .gauge_only_background = true,
    .override_border = true, .override_foreground = true,
    .override_warning = true,
    .background = VFD_BACKGROUND, .border = VFD_INACTIVE,
    .foreground = VFD_FOREGROUND, .warning = VFD_WARNING,
  },
    .draw_radial = draw_vfd_radial,
    .draw_linear = draw_vfd_linear,
    .draw_gps_driving = draw_driving_gps,
    .draw_gps = draw_vfd_gps,
    .draw_tpms = draw_vfd_tpms,
};

static const ThemeVTable analog_theme = {
  .style = {
    .label_font = THEME_ANALOG_LABEL_FONT,
    .value_font = THEME_ANALOG_VALUE_FONT,
    .value_slant = CAIRO_FONT_SLANT_NORMAL,
    .value_weight = CAIRO_FONT_WEIGHT_BOLD,
    .override_background = true, .suppress_border = true,
    .override_foreground = true,
    .background = ANALOG_BACKGROUND, .foreground = ANALOG_FOREGROUND,
  },
    .draw_radial = draw_analog_radial,
    .draw_linear = draw_analog_linear,
    .draw_gps_driving = draw_driving_gps,
    .draw_gps = draw_analog_gps,
    .draw_tpms = draw_analog_tpms,
};

const ThemeVTable *theme_get(DisplayTheme theme) {
  switch (theme) {
  case DISPLAY_ANALOG_1970S:
    return &analog_theme;
  case DISPLAY_JAPANESE_VFD:
    return &vfd_theme;
  default:
    return &classic_theme;
  }
}
