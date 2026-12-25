#ifndef APPEARANCE_H
#define APPEARANCE_H

/* DisplayTheme is the existing renderer/style selector. Color themes are
 * independent and their RGB values use the same 0xRRGGBB format as panels. */
typedef enum { DISPLAY_CLASSIC, DISPLAY_JAPANESE_VFD, DISPLAY_ANALOG_1970S, DISPLAY_STYLE_COUNT } DisplayTheme;

/* Semantic roles are independent of both renderer and RGB values. */
typedef enum {
  COLOR_FOREGROUND, COLOR_BACKGROUND, COLOR_SECONDARY, COLOR_ACCENT,
  COLOR_INACTIVE, COLOR_BORDER, COLOR_LOW_WARNING, COLOR_HIGH_WARNING,
  COLOR_CRITICAL, COLOR_UNAVAILABLE
} ColorRole;

#define DEFAULT_BACKGROUND_BLEND 1.0
#define DEFAULT_GLOW 0.15

typedef struct {
  const char *name;
  unsigned int background, foreground, secondary, accent, inactive, border;
  unsigned int low_warning, high_warning, critical, unavailable;
} ColorTheme;

typedef struct {
  const ColorTheme *palette;
  double background_blend;
  double glow;
} AppearanceProfile;

/* A NULL common palette selects each style's own default. */
AppearanceProfile appearance_profile_defaults(DisplayTheme style,
    const ColorTheme *common_palette, double background_blend, double glow);

/* Returns a pointer to an immutable palette, or NULL for an unknown name. */
const ColorTheme *color_theme_get(const char *name);
const char *display_theme_name(DisplayTheme style);
const ColorTheme *appearance_default_palette(DisplayTheme style);
unsigned int color_theme_rgb(const ColorTheme *palette, ColorRole role);
ColorRole color_role_for_value(double value, double low_warn, double high_warn);
/* Blend an opaque 0xRRGGBB background with black. 0 = black, 1 = unchanged. */
unsigned int color_background_blend(unsigned int rgb, double blend);

/* Interpret the YAML appearance keys. A palette is always selected on success.
 * NULL inputs mean omitted keys. Returns NULL on success, or an error
 * message without modifying either output on failure. */
const char *appearance_parse(const char *theme, const char *style,
                             DisplayTheme *display, const ColorTheme **palette);

#endif
