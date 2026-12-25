/* This test also builds standalone without GTK or LibCYAML. */
#undef NDEBUG
#include <assert.h>
#include <stddef.h>
#include <math.h>
#include <string.h>
#include "appearance.h"

static void expect(const char *theme, const char *style, DisplayTheme expected,
                   const char *color) {
  DisplayTheme display;
  const ColorTheme *palette;
  assert(!appearance_parse(theme, style, &display, &palette));
  assert(display == expected);
  if (!color) {
    assert(palette == appearance_default_palette(expected));
  } else {
    assert(palette == color_theme_get(color));
    assert(!strcmp(palette->name, color));
  }
}

int main(void) {
  const char *names[] = {"amber", "green", "red", "white", "ice_blue", "teal", "ivory"};
  const char *styles[] = {"classic", "japanese_vfd", "analog_1970s"};
  expect(NULL, NULL, DISPLAY_CLASSIC, NULL);
  for (size_t i = 0; i < sizeof styles / sizeof styles[0]; ++i) {
    DisplayTheme style = (DisplayTheme)i;
    assert(!strcmp(display_theme_name(style), styles[i]));
    expect(styles[i], NULL, style, NULL);
    expect(NULL, styles[i], style, NULL);
    for (size_t j = 0; j < sizeof names / sizeof names[0]; ++j)
      expect(names[j], styles[i], style, names[j]);
  }
  for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
    expect(names[i], NULL, DISPLAY_CLASSIC, names[i]);
    const ColorTheme *p = color_theme_get(names[i]);
    assert(p->foreground != p->background);
    assert(p->critical == color_theme_get("amber")->critical);
    assert(p->high_warning == color_theme_get("amber")->high_warning);
    assert(p->low_warning == color_theme_get("amber")->low_warning);
  }
  for (int i = 0; i < DISPLAY_STYLE_COUNT; ++i) {
    AppearanceProfile profile = appearance_profile_defaults((DisplayTheme)i,
        NULL, DEFAULT_BACKGROUND_BLEND, DEFAULT_GLOW);
    assert(profile.palette == appearance_default_palette((DisplayTheme)i));
    assert(profile.background_blend == 1.0 && profile.glow == 0.15);
    profile = appearance_profile_defaults((DisplayTheme)i, color_theme_get("red"), 0.0, 0.4);
    assert(profile.palette == color_theme_get("red"));
    assert(profile.background_blend == 0.0 && profile.glow == 0.4);
  }
  assert(color_theme_rgb(NULL, COLOR_LOW_WARNING) == color_theme_get("amber")->low_warning);
  const ColorTheme *amber = color_theme_get("amber");
  const unsigned int colors[] = {amber->foreground, amber->background, amber->secondary,
    amber->accent, amber->inactive, amber->border, amber->low_warning, amber->high_warning,
    amber->critical, amber->unavailable};
  for (size_t i = 0; i < sizeof colors / sizeof colors[0]; ++i) {
    assert(color_theme_rgb(amber, (ColorRole)i) == colors[i]);
    assert(color_theme_rgb(NULL, (ColorRole)i) == colors[i]);
  }
  assert(color_background_blend(amber->background, DEFAULT_BACKGROUND_BLEND) == amber->background);
  assert(color_background_blend(amber->background, 0.0) == 0);
  assert(color_background_blend(amber->background, 0.5) == 0x0c0904);
  assert(color_background_blend(0x071310, 0.5) == 0x040a08);
  assert(color_background_blend(0xffffff, 0.5) == 0x808080);
  assert(color_background_blend(0x123456, -1.0) == 0);
  assert(color_background_blend(0x123456, 2.0) == 0x123456);
  assert(color_background_blend(0x123456, NAN) == 0x123456);
  assert(color_role_for_value(0.5, 1, 3) == COLOR_LOW_WARNING);
  assert(color_role_for_value(1, 1, 3) == COLOR_FOREGROUND);
  assert(color_role_for_value(3, 1, 3) == COLOR_FOREGROUND);
  assert(color_role_for_value(3.5, 1, 3) == COLOR_HIGH_WARNING);
  assert(color_role_for_value(99, 0, 0) == COLOR_FOREGROUND);
  assert(color_role_for_value(NAN, 1, 3) == COLOR_UNAVAILABLE);
  assert(color_role_for_value(INFINITY, 1, 3) == COLOR_UNAVAILABLE);
  assert(!color_theme_get(NULL));
  assert(!color_theme_get("purple"));
  assert(!display_theme_name((DisplayTheme)99));
  DisplayTheme display = DISPLAY_ANALOG_1970S;
  const ColorTheme *palette = color_theme_get("amber");
  assert(appearance_parse("purple", NULL, &display, &palette));
  assert(appearance_parse("amber", "purple", &display, &palette));
  assert(appearance_parse("classic", "analog_1970s", &display, &palette));
  assert(appearance_parse("", NULL, &display, &palette));
  assert(display == DISPLAY_ANALOG_1970S && palette == color_theme_get("amber"));
  return 0;
}
