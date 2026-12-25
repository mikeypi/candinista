#include "appearance.h"
#include <stddef.h>
#include <math.h>
#include <string.h>

/* Warning and unavailable colors have the same meaning in every palette. */
#define STATUS_COLORS \
  .low_warning = 0x8ed6ff, .high_warning = 0xff6750, \
  .critical = 0xff3232, .unavailable = 0x929292

static const ColorTheme palettes[] = {
  {
    .name = "amber", .background = 0x181208, .foreground = 0xffb340,
    .secondary = 0xc48b42, .accent = 0xffd08a, .inactive = 0x49341b,
    .border = 0x70512b, STATUS_COLORS,
  },
  {
    .name = "green", .background = 0x09170d, .foreground = 0x73ef83,
    .secondary = 0x50ad64, .accent = 0xb0ffbc, .inactive = 0x25482c,
    .border = 0x396d45, STATUS_COLORS,
  },
  {
    .name = "red", .background = 0x190909, .foreground = 0xff5353,
    .secondary = 0xc56868, .accent = 0xff9292, .inactive = 0x502020,
    .border = 0x743636, STATUS_COLORS,
  },
  {
    .name = "white", .background = 0x111317, .foreground = 0xf0f0f0,
    .secondary = 0xaab1bd, .accent = 0xcadfff, .inactive = 0x373b42,
    .border = 0x575e6a, STATUS_COLORS,
  },
  {
    .name = "ice_blue", .background = 0x09151c, .foreground = 0x75d8ff,
    .secondary = 0x58a4c0, .accent = 0xb5efff, .inactive = 0x234554,
    .border = 0x39687c, STATUS_COLORS,
  },
  {
    .name = "teal", .background = 0x071310, .foreground = 0x74f5c2,
    .secondary = 0x51b995, .accent = 0xb0ffe2, .inactive = 0x245044,
    .border = 0x386d5b, STATUS_COLORS,
  },
  {
    .name = "ivory", .background = 0x090909, .foreground = 0xe5dfc9,
    .secondary = 0x99968b, .accent = 0xf28a36, .inactive = 0x292929,
    .border = 0x454545, STATUS_COLORS,
  },
};
#undef STATUS_COLORS

const ColorTheme *color_theme_get(const char *name) {
  if (name)
    for (size_t i = 0; i < sizeof palettes / sizeof palettes[0]; ++i)
      if (!strcmp(name, palettes[i].name))
        return &palettes[i];
  return NULL;
}

const ColorTheme *appearance_default_palette(DisplayTheme style) {
  switch (style) {
  case DISPLAY_JAPANESE_VFD: return color_theme_get("teal");
  case DISPLAY_ANALOG_1970S: return color_theme_get("ivory");
  default: return color_theme_get("amber");
  }
}

AppearanceProfile appearance_profile_defaults(DisplayTheme style,
    const ColorTheme *common_palette, double background_blend, double glow) {
  return (AppearanceProfile){
    common_palette ? common_palette : appearance_default_palette(style),
    background_blend, glow
  };
}

unsigned int color_theme_rgb(const ColorTheme *palette, ColorRole role) {
  if (!palette) palette = appearance_default_palette(DISPLAY_CLASSIC);
  switch (role) {
  case COLOR_FOREGROUND:   return palette->foreground;
  case COLOR_BACKGROUND:   return palette->background;
  case COLOR_SECONDARY:    return palette->secondary;
  case COLOR_ACCENT:       return palette->accent;
  case COLOR_INACTIVE:     return palette->inactive;
  case COLOR_BORDER:       return palette->border;
  case COLOR_LOW_WARNING:  return palette->low_warning;
  case COLOR_HIGH_WARNING: return palette->high_warning;
  case COLOR_CRITICAL:     return palette->critical;
  case COLOR_UNAVAILABLE:  return palette->unavailable;
  }
  return palette->foreground;
}

unsigned int color_background_blend(unsigned int rgb, double blend) {
  rgb &= 0xffffffu;
  /* Configuration validates the range. Retain the original if called with
   * a non-finite value, and clamp finite values defensively. */
  if (!isfinite(blend) || blend >= 1.0) return rgb;
  if (blend <= 0.0) return 0;
  unsigned int result = 0;
  for (unsigned int shift = 0; shift <= 16; shift += 8) {
    unsigned int channel = (rgb >> shift) & 0xffu;
    result |= (unsigned int)(channel * blend + 0.5) << shift;
  }
  return result;
}

ColorRole color_role_for_value(double value, double low_warn, double high_warn) {
  if (!isfinite(value)) return COLOR_UNAVAILABLE;
  if (low_warn != high_warn) {
    if (value > high_warn) return COLOR_HIGH_WARNING;
    if (value < low_warn) return COLOR_LOW_WARNING;
  }
  return COLOR_FOREGROUND;
}

const char *display_theme_name(DisplayTheme style) {
  switch (style) {
  case DISPLAY_CLASSIC: return "classic";
  case DISPLAY_JAPANESE_VFD: return "japanese_vfd";
  case DISPLAY_ANALOG_1970S: return "analog_1970s";
  default: return NULL;
  }
}

static int display_theme_read(const char *name, DisplayTheme *style) {
  if (!name) return 0;
  for (DisplayTheme i = DISPLAY_CLASSIC; i <= DISPLAY_ANALOG_1970S; ++i) {
    if (!strcmp(name, display_theme_name(i))) {
      *style = i;
      return 1;
    }
  }
  return 0;
}

const char *appearance_parse(const char *theme, const char *style,
                             DisplayTheme *display, const ColorTheme **palette) {
  DisplayTheme selected = DISPLAY_CLASSIC;
  const ColorTheme *colors = NULL;
  if (style && !display_theme_read(style, &selected))
    return "unknown gauge style (expected classic, japanese_vfd or analog_1970s)";
  if (theme) {
    DisplayTheme legacy;
    if (display_theme_read(theme, &legacy)) {
      if (style)
        return "legacy style in theme cannot be combined with style";
      selected = legacy;
    } else {
      colors = color_theme_get(theme);
      if (!colors)
        return "unknown color theme (expected amber, green, red, white, ice_blue, teal or ivory)";
    }
  }
  *display = selected;
  *palette = colors ? colors : appearance_default_palette(selected);
  return NULL;
}
