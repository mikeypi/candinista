#include <cyaml/cyaml.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include "candinista.h"
#include "registers.h"
#include "cyaml-config.h"
#include "panel_specs.h"

/* Keep the wire format separate from runtime Sensor ownership and defaults. */
typedef struct {
  char *name, *can_id, *scale;
  double offset;
  char *raw_min, *raw_max, *raw_invalid;
  unsigned int mask;
  bool is_signed, little_endian, multiplexed;
  int can_data_offset, can_data_width;
  char *reg;
  unsigned int multiplexer_offset, multiplexer_value;
  gint64 timeout;
  double *x_values, *y_values;
  unsigned int x_values_count, y_values_count;
} SensorYaml;

#define REGISTER_INPUTS(X) \
  X(value) \
  X(latitude) \
  X(longitude) \
  X(speed) \
  X(altitude) \
  X(satellite_count) \
  X(status) \
  X(heading_motion) \
  X(vehicle_motion) \
  X(acceleration_x) \
  X(acceleration_y) \
  X(acceleration_z) \
  X(utc_year) \
  X(utc_month) \
  X(utc_day) \
  X(utc_hour) \
  X(utc_minute) \
  X(utc_second) \
  X(front_left_pressure) \
  X(front_left_temperature) \
  X(front_left_battery_voltage) \
  X(front_right_pressure) \
  X(front_right_temperature) \
  X(front_right_battery_voltage) \
  X(rear_left_pressure) \
  X(rear_left_temperature) \
  X(rear_left_battery_voltage) \
  X(rear_right_pressure) \
  X(rear_right_temperature) \
  X(rear_right_battery_voltage) \
  X(front_left_leak) \
  X(front_right_leak) \
  X(rear_left_leak) \
  X(rear_right_leak)

typedef struct {
#define INPUT_MEMBER(name) char *name;
  REGISTER_INPUTS(INPUT_MEMBER)
#undef INPUT_MEMBER
} RegisterInputsYaml;

typedef struct {
  char *type, *label, *output_format, *units;
  bool border;
  char *pressure_units, *temperature_units, *min_value, *max_value;
  double low_warn, high_warn;
  /* Deprecated YAML keys: accepted on input, ignored, never exported. */
  char *foreground_color, *background_color, *timeout_warn_color;
  char *low_warn_color, *high_warn_color;
  int row_index, column_index, layer_index;
  char *row_span, *column_span;
  RegisterInputsYaml registers;
} PanelYaml;

typedef struct {
  char *can_id, *enabled;
  unsigned int interval_ms;
} LoggingFrameYaml;

typedef struct {
  char *default_interval_ms, *default_enabled;
  LoggingFrameYaml *frames;
  unsigned int frames_count;
} LoggingYaml;

typedef struct {
  char *theme, *glow, *background_blend;
} AppearanceYaml;

typedef struct {
  AppearanceYaml classic, japanese_vfd, analog_1970s;
} StylesYaml;

typedef struct {
  char *theme, *style;
  char *glow, *background_blend;
  StylesYaml styles;
  LoggingYaml logging;
  PanelYaml *panels;
  unsigned int panels_count;
  SensorYaml *sensors;
  unsigned int sensors_count;
} RootYaml;

#define OPT (CYAML_FLAG_POINTER | CYAML_FLAG_OPTIONAL)
static const cyaml_schema_value_t number = {
  CYAML_VALUE_FLOAT(CYAML_FLAG_DEFAULT, double),
};
static const cyaml_schema_field_t sensor_fields[] = {
  CYAML_FIELD_STRING_PTR("name", CYAML_FLAG_POINTER, SensorYaml, name, 1, CYAML_UNLIMITED),
  CYAML_FIELD_STRING_PTR("can_id", CYAML_FLAG_POINTER, SensorYaml, can_id, 1, 32),
  CYAML_FIELD_INT("can_data_offset", CYAML_FLAG_DEFAULT, SensorYaml, can_data_offset),
  CYAML_FIELD_INT("can_data_width", CYAML_FLAG_DEFAULT, SensorYaml, can_data_width),
  CYAML_FIELD_STRING_PTR("register", CYAML_FLAG_POINTER, SensorYaml, reg, 1, 79),
  CYAML_FIELD_STRING_PTR("scale", OPT, SensorYaml, scale, 1, 128),
  CYAML_FIELD_FLOAT("offset", CYAML_FLAG_OPTIONAL, SensorYaml, offset),
  CYAML_FIELD_STRING_PTR("raw_min", OPT, SensorYaml, raw_min, 1, 128),
  CYAML_FIELD_STRING_PTR("raw_max", OPT, SensorYaml, raw_max, 1, 128),
  CYAML_FIELD_STRING_PTR("raw_invalid", OPT, SensorYaml, raw_invalid, 1, 128),
  CYAML_FIELD_UINT("mask", CYAML_FLAG_OPTIONAL, SensorYaml, mask),
  CYAML_FIELD_BOOL("signed", CYAML_FLAG_OPTIONAL, SensorYaml, is_signed),
  CYAML_FIELD_BOOL("little_endian", CYAML_FLAG_OPTIONAL, SensorYaml, little_endian),
  CYAML_FIELD_BOOL("multiplexed", CYAML_FLAG_OPTIONAL, SensorYaml, multiplexed),
  CYAML_FIELD_UINT("multiplexer_offset", CYAML_FLAG_OPTIONAL, SensorYaml, multiplexer_offset),
  CYAML_FIELD_UINT("multiplexer_value", CYAML_FLAG_OPTIONAL, SensorYaml, multiplexer_value),
  CYAML_FIELD_INT("timeout", CYAML_FLAG_OPTIONAL, SensorYaml, timeout),
  CYAML_FIELD_SEQUENCE("x_values", OPT, SensorYaml, x_values, &number, 2, INT_MAX),
  CYAML_FIELD_SEQUENCE("y_values", OPT, SensorYaml, y_values, &number, 2, INT_MAX),
  CYAML_FIELD_END
};
static const cyaml_schema_value_t sensor_value = {
  CYAML_VALUE_MAPPING(CYAML_FLAG_DEFAULT, SensorYaml, sensor_fields),
};
static const cyaml_schema_field_t register_fields[] = {
#define INPUT_FIELD(name) CYAML_FIELD_STRING_PTR(#name, OPT, RegisterInputsYaml, name, 1, 79),
  REGISTER_INPUTS(INPUT_FIELD)
#undef INPUT_FIELD
  CYAML_FIELD_END
};
#define PANEL_STRING(key, field, max) \
  CYAML_FIELD_STRING_PTR(key, OPT, PanelYaml, field, 0, max)
static const cyaml_schema_field_t panel_fields[] = {
  CYAML_FIELD_STRING_PTR("type", CYAML_FLAG_POINTER, PanelYaml, type, 1, 79),
  CYAML_FIELD_INT("row_index", CYAML_FLAG_OPTIONAL, PanelYaml, row_index),
  CYAML_FIELD_INT("column_index", CYAML_FLAG_OPTIONAL, PanelYaml, column_index),
  CYAML_FIELD_INT("layer_index", CYAML_FLAG_OPTIONAL, PanelYaml, layer_index),
  PANEL_STRING("row_span", row_span, 32),
  PANEL_STRING("column_span", column_span, 32),
  CYAML_FIELD_BOOL("border", CYAML_FLAG_OPTIONAL, PanelYaml, border),
  PANEL_STRING("label", label, 79),
  PANEL_STRING("output_format", output_format, 79),
  PANEL_STRING("units", units, 79),
  PANEL_STRING("pressure_units", pressure_units, 79),
  PANEL_STRING("temperature_units", temperature_units, 79),
  PANEL_STRING("min_value", min_value, 128),
  PANEL_STRING("max_value", max_value, 128),
  CYAML_FIELD_FLOAT("low_warn", CYAML_FLAG_OPTIONAL, PanelYaml, low_warn),
  CYAML_FIELD_FLOAT("high_warn", CYAML_FLAG_OPTIONAL, PanelYaml, high_warn),
  PANEL_STRING("foreground_color", foreground_color, 32),
  PANEL_STRING("background_color", background_color, 32),
  PANEL_STRING("timeout_warn_color", timeout_warn_color, 32),
  PANEL_STRING("low_warn_color", low_warn_color, 32),
  PANEL_STRING("high_warn_color", high_warn_color, 32),
  CYAML_FIELD_MAPPING("registers", CYAML_FLAG_OPTIONAL, PanelYaml, registers, register_fields),
  CYAML_FIELD_END
};
#undef PANEL_STRING
static const cyaml_schema_value_t panel_value = {
  CYAML_VALUE_MAPPING(CYAML_FLAG_DEFAULT, PanelYaml, panel_fields),
};
static const cyaml_schema_field_t logging_frame_fields[] = {
  CYAML_FIELD_STRING_PTR("can_id", CYAML_FLAG_POINTER, LoggingFrameYaml, can_id, 1, 32),
  CYAML_FIELD_UINT("interval_ms", CYAML_FLAG_DEFAULT, LoggingFrameYaml, interval_ms),
  CYAML_FIELD_STRING_PTR("enabled", OPT, LoggingFrameYaml, enabled, 1, 5),
  CYAML_FIELD_END
};
static const cyaml_schema_value_t logging_frame_value = {
  CYAML_VALUE_MAPPING(CYAML_FLAG_DEFAULT, LoggingFrameYaml, logging_frame_fields),
};
static const cyaml_schema_field_t logging_fields[] = {
  CYAML_FIELD_STRING_PTR("default_interval_ms", OPT, LoggingYaml, default_interval_ms, 1, 32),
  CYAML_FIELD_STRING_PTR("default_enabled", OPT, LoggingYaml, default_enabled, 1, 5),
  CYAML_FIELD_SEQUENCE("frames", OPT, LoggingYaml, frames, &logging_frame_value, 0, INT_MAX),
  CYAML_FIELD_END
};
static const cyaml_schema_field_t appearance_fields[] = {
  CYAML_FIELD_STRING_PTR("theme", OPT, AppearanceYaml, theme, 1, 32),
  CYAML_FIELD_STRING_PTR("glow", OPT, AppearanceYaml, glow, 1, 32),
  CYAML_FIELD_STRING_PTR("background_blend", OPT, AppearanceYaml, background_blend, 1, 32),
  CYAML_FIELD_END
};
static const cyaml_schema_field_t styles_fields[] = {
  CYAML_FIELD_MAPPING("classic", CYAML_FLAG_OPTIONAL, StylesYaml, classic, appearance_fields),
  CYAML_FIELD_MAPPING("japanese_vfd", CYAML_FLAG_OPTIONAL, StylesYaml, japanese_vfd, appearance_fields),
  CYAML_FIELD_MAPPING("analog_1970s", CYAML_FLAG_OPTIONAL, StylesYaml, analog_1970s, appearance_fields),
  CYAML_FIELD_END
};
/* The flat export schema deliberately omits the optional embedded styles
 * mapping; the load schema accepts both formats. */
#define ROOT_FIELDS \
  CYAML_FIELD_STRING_PTR("glow", OPT, RootYaml, glow, 1, 32), \
  CYAML_FIELD_STRING_PTR("background_blend", OPT, RootYaml, background_blend, 1, 32), \
  CYAML_FIELD_STRING_PTR("theme", OPT, RootYaml, theme, 1, 32), \
  CYAML_FIELD_MAPPING("logging", CYAML_FLAG_OPTIONAL, RootYaml, logging, logging_fields), \
  CYAML_FIELD_SEQUENCE("sensors", CYAML_FLAG_POINTER, RootYaml, sensors, &sensor_value, 0, INT_MAX), \
  CYAML_FIELD_SEQUENCE("panels", OPT, RootYaml, panels, &panel_value, 0, INT_MAX),

static const cyaml_schema_field_t root_fields[] = {
  CYAML_FIELD_STRING_PTR("style", OPT, RootYaml, style, 1, 32),
  CYAML_FIELD_MAPPING("styles", CYAML_FLAG_OPTIONAL, RootYaml, styles, styles_fields),
  ROOT_FIELDS
  CYAML_FIELD_END
};
static const cyaml_schema_field_t flat_root_fields[] = {
  CYAML_FIELD_STRING_PTR("style", OPT, RootYaml, style, 1, 32),
  ROOT_FIELDS
  CYAML_FIELD_END
};
#undef ROOT_FIELDS
static const cyaml_schema_value_t root_schema = {
  CYAML_VALUE_MAPPING(CYAML_FLAG_POINTER, RootYaml, root_fields),
};
static const cyaml_schema_value_t flat_root_schema = {
  CYAML_VALUE_MAPPING(CYAML_FLAG_POINTER, RootYaml, flat_root_fields),
};
static const cyaml_config_t cyaml_config = {
  .log_fn = cyaml_log, .mem_fn = cyaml_mem, .log_level = CYAML_LOG_WARNING,
};

/* Missing flags preserve the existing always-enabled logging policy. */
static bool read_logging_disabled(const char *s, bool *disabled) {
  if (!s || !g_ascii_strcasecmp(s, "true")) {
    *disabled = false;
    return true;
  }
  if (!g_ascii_strcasecmp(s, "false")) {
    *disabled = true;
    return true;
  }
  return false;
}

static bool read_double(const char *s, double fallback, double *out) {
  if (!s) { *out = fallback; return true; }
  char *end;
  errno = 0;
  *out = g_ascii_strtod(s, &end);
  return !errno && end != s && !*end && isfinite(*out);
}
static bool appearance_number(const char *s, double fallback, double *out) {
  return read_double(s, fallback, out) && *out >= 0.0 && *out <= 1.0;
}

static bool load_appearance(const RootYaml *root, Configuration *cfg, const char *path) {
  const ColorTheme *global_palette;
  const char *error = appearance_parse(root->theme, root->style, &cfg->theme, &global_palette);
  if (error) {
    fprintf(stderr, "%s: %s (theme=%s, style=%s)\n", path, error,
        root->theme ? root->theme : "(omitted)", root->style ? root->style : "(omitted)");
    return false;
  }
  double glow, blend;
  if (!appearance_number(root->glow, DEFAULT_GLOW, &glow)) {
    fprintf(stderr, "%s: glow must be between 0 and 1\n", path);
    return false;
  }
  if (!appearance_number(root->background_blend, DEFAULT_BACKGROUND_BLEND, &blend)) {
    fprintf(stderr, "%s: background_blend must be between 0 and 1\n", path);
    return false;
  }
  const AppearanceYaml *wire[DISPLAY_STYLE_COUNT] = {
    [DISPLAY_CLASSIC] = &root->styles.classic,
    [DISPLAY_JAPANESE_VFD] = &root->styles.japanese_vfd,
    [DISPLAY_ANALOG_1970S] = &root->styles.analog_1970s
  };
  /* Empty mappings contain no overrides. With actual overrides, a root
   * palette is a common fallback only when explicitly named. */
  for (int i = 0; i < DISPLAY_STYLE_COUNT; ++i)
    if (wire[i]->theme || wire[i]->glow || wire[i]->background_blend)
      cfg->style_profiles = true;
  if (cfg->style_profiles && !color_theme_get(root->theme))
    global_palette = NULL;
  for (int i = 0; i < DISPLAY_STYLE_COUNT; ++i) {
    AppearanceProfile *profile = &cfg->profiles[i];
    const AppearanceYaml *y = wire[i];
    *profile = appearance_profile_defaults((DisplayTheme)i, global_palette, blend, glow);
    const char *field = NULL;
    if (y->theme && !(profile->palette = color_theme_get(y->theme)))
      field = "theme must name a color palette (not a gauge style)";
    else if (!appearance_number(y->background_blend, blend, &profile->background_blend))
      field = "background_blend must be between 0 and 1";
    else if (!appearance_number(y->glow, glow, &profile->glow))
      field = "glow must be between 0 and 1";
    if (field) {
      fprintf(stderr, "%s: styles.%s.%s\n", path, display_theme_name((DisplayTheme)i), field);
      return false;
    }
  }
  return true;
}

static const char *validate_sensor(const SensorYaml *y, Sensor *s) {
  char *end;
  errno = 0;
  unsigned long id = strtoul(y -> can_id, &end, 16);
  if (errno || end == y -> can_id || *end || id > 0x1fffffffUL || y -> can_id[0] == '-')
    return "invalid CAN ID";
  if (y -> can_data_offset < 0 || y -> can_data_width < 1 ||
      y -> can_data_width > 4 || y -> can_data_offset > 8 - y -> can_data_width)
    return "invalid CAN field offset or width";
  if (y -> timeout < 0)
    return "invalid timeout";
  s -> can_id = (uint32_t)id;
  if (y -> mask && (y -> is_signed || (uint64_t)y -> mask >= (UINT64_C(1) << (8 * y -> can_data_width))))
    return "invalid unsigned field mask";
  s -> mask = y -> mask;
  s -> is_signed = y -> is_signed;
  s -> multiplexed = y -> multiplexed;
  if (s -> multiplexed && (y -> multiplexer_offset >= 8 || y -> multiplexer_value > 255))
    return "invalid multiplexer offset or value";
  if (!read_double(y -> scale, 1, &s -> scale) || !isfinite(y -> offset))
    return "invalid scale or offset";
  s -> offset = y -> offset;
  s->has_raw_min = y->raw_min != NULL;
  if (!read_double(y->raw_min, 0, &s->raw_min) || trunc(s->raw_min) != s->raw_min)
    return "invalid raw_min (expected integer)";
  s->has_raw_max = y->raw_max != NULL;
  if (!read_double(y->raw_max, 0, &s->raw_max) || trunc(s->raw_max) != s->raw_max)
    return "invalid raw_max (expected integer)";
  s->has_raw_invalid = y->raw_invalid != NULL;
  if (!read_double(y->raw_invalid, 0, &s->raw_invalid) || trunc(s->raw_invalid) != s->raw_invalid)
    return "invalid raw_invalid (expected integer)";
  double raw_lo = y->is_signed ? -ldexp(1.0, 8 * y->can_data_width - 1) : 0;
  double raw_hi = y->is_signed ? -raw_lo - 1 : ldexp(1.0, 8 * y->can_data_width) - 1;
  if (y->mask) raw_hi = y->mask;
  if (s->has_raw_min && (s->raw_min < raw_lo || s->raw_min > raw_hi))
    return "raw_min outside decoded field range";
  if (s->has_raw_max && (s->raw_max < raw_lo || s->raw_max > raw_hi))
    return "raw_max outside decoded field range";
  if (s->has_raw_invalid && (s->raw_invalid < raw_lo || s->raw_invalid > raw_hi))
    return "raw_invalid outside decoded field range";
  if (s->has_raw_min && s->has_raw_max && s->raw_min > s->raw_max)
    return "raw_min exceeds raw_max";
  if (y -> x_values_count != y -> y_values_count || (!!y -> x_values != !!y -> y_values))
    return "interpolation arrays must both exist and have equal lengths";
  if (y -> x_values_count) {
    for (unsigned int i = 0; i < y -> x_values_count; ++i)
      if (!isfinite(y -> x_values[i]) || !isfinite(y -> y_values[i]))
        return "non-finite interpolation value";
    if (!interpolation_validate(y -> x_values, y -> x_values_count))
      return "interpolation X coordinates must be strictly monotonic";
  }
  return NULL;
}

static const char *construct_sensor(const SensorYaml *y, Sensor *s) {
  if (y -> x_values_count) {
    size_t bytes = (size_t)y -> x_values_count * sizeof(double);
    s -> x_values = malloc(bytes); s -> y_values = malloc(bytes);
    if (!s -> x_values || !s -> y_values) return "out of memory";
    memcpy(s -> x_values, y -> x_values, bytes);
    memcpy(s -> y_values, y -> y_values, bytes);
    s -> n_values = y -> x_values_count;
    interpolation_array_sort(s -> x_values, s -> y_values, (int)s -> n_values);
  }
  s -> name = strdup(y -> name);
  if (!s -> name) return "out of memory";
  s -> can_data_offset = y -> can_data_offset; s -> can_data_width = y -> can_data_width;
  s -> register_name = strdup(y -> reg);
  if (!s -> register_name) return "out of memory";
  s -> little_endian = y -> little_endian;
  s -> multiplexer_offset = y -> multiplexer_offset; s -> multiplexer_value = y -> multiplexer_value;
  return NULL;
}

/* Only a single double conversion (or literal text) is safe for snprintf. */
static bool valid_format(const char *s) {
  unsigned int conversions = 0;
  for (; *s; ++s) {
    if (*s != '%') continue;
    ++s;
    if (*s == '%') continue;
    if (++conversions > 1) return false;
    while (*s && strchr("-+ #0", *s)) ++s;
    while (g_ascii_isdigit(*s)) ++s;
    if (*s == '.') {
      ++s;
      while (g_ascii_isdigit(*s)) ++s;
    }
    if (*s == 'l') ++s;
    if (!*s || !strchr("aAeEfFgG", *s)) return false;
  }
  return true;
}
static panel_type read_panel_type(const char *s) {
  static const char *names[] = {"radial_pressure", "radial_temperature",
    "linear_pressure", "linear_temperature", "info", "tpms", "gps", "text",
    "vertical_linear_pressure", "vertical_linear_temperature", "gps_driving"};
  for (unsigned int i = 0; i < G_N_ELEMENTS(names); ++i)
    if (!g_ascii_strcasecmp(s, names[i])) return (panel_type)i;
  return UNKNOWN_PANEL;
}
static bool read_units(const char *s, unit_type *out) {
  if (!s) return true;
  *out = enum_from_unit_str(s);
  return *out != UNKNOWN_UNIT || !g_ascii_strcasecmp(s, "none");
}
/* YAML input names are independent of their order in the document.
 * These slot arrays preserve the existing renderer/register group order. */
typedef enum {
#define INPUT_ENUM(name) INPUT_##name,
  REGISTER_INPUTS(INPUT_ENUM)
#undef INPUT_ENUM
  INPUT_COUNT
} InputSlot;

typedef struct { const char *name; size_t offset; } InputDescriptor;
static const InputDescriptor input_descriptors[] = {
#define INPUT_DESCRIPTOR(name) [INPUT_##name] = {#name, offsetof(RegisterInputsYaml, name)},
  REGISTER_INPUTS(INPUT_DESCRIPTOR)
#undef INPUT_DESCRIPTOR
};
#undef REGISTER_INPUTS

static const InputSlot single_inputs[] = {
  INPUT_value,
};
static const InputSlot gps_inputs[] = {
  INPUT_latitude,
  INPUT_longitude,
  INPUT_speed,
  INPUT_altitude,
  INPUT_satellite_count,
  INPUT_status,
  INPUT_heading_motion,
  INPUT_vehicle_motion,
  INPUT_acceleration_x,
  INPUT_acceleration_y,
  INPUT_acceleration_z,
  INPUT_utc_year,
  INPUT_utc_month,
  INPUT_utc_day,
  INPUT_utc_hour,
  INPUT_utc_minute,
  INPUT_utc_second,
};
static const InputSlot tpms_inputs[] = {
  INPUT_front_left_pressure,
  INPUT_front_left_temperature,
  INPUT_front_left_battery_voltage,
  INPUT_front_right_pressure,
  INPUT_front_right_temperature,
  INPUT_front_right_battery_voltage,
  INPUT_rear_left_pressure,
  INPUT_rear_left_temperature,
  INPUT_rear_left_battery_voltage,
  INPUT_rear_right_pressure,
  INPUT_rear_right_temperature,
  INPUT_rear_right_battery_voltage,
  INPUT_front_left_leak, INPUT_front_right_leak,
  INPUT_rear_left_leak, INPUT_rear_right_leak,
};

static const InputSlot *panel_inputs(panel_type type, unsigned int *count) {
  switch (type) {
  case GPS_DRIVING_PANEL:
  case GPS_PANEL: *count = G_N_ELEMENTS(gps_inputs); return gps_inputs;
  case TPMS_PANEL: *count = G_N_ELEMENTS(tpms_inputs); return tpms_inputs;
  case RADIAL_PRESSURE_PANEL: case RADIAL_TEMPERATURE_PANEL:
  case VERTICAL_LINEAR_PRESSURE_PANEL: case VERTICAL_LINEAR_TEMPERATURE_PANEL:
  case LINEAR_PRESSURE_PANEL: case LINEAR_TEMPERATURE_PANEL: case TEXT_PANEL:
    *count = G_N_ELEMENTS(single_inputs); return single_inputs;
  default: *count = 0; return NULL;
  }
}

static char *input_get(const RegisterInputsYaml *inputs, InputSlot slot) {
  return *(char *const *)((const char *)inputs + input_descriptors[slot].offset);
}

static void input_set(RegisterInputsYaml *inputs, InputSlot slot, char *symbol) {
  *(char **)((char *)inputs + input_descriptors[slot].offset) = symbol;
}

typedef struct {
  panel_type type;
  unsigned int registers_count;
  unsigned int register_ids[RLAST - RZERO];
  int row_span, column_span;
  double min, max;
  unit_type units, pressure, temperature;
} PanelValidated;

/* Optional strings distinguish an omitted span from an explicit zero. */
static bool read_span(const char *s, int *out) {
  if (!s) { *out = 1; return true; }
  char *end;
  errno = 0;
  gint64 value = g_ascii_strtoll(s, &end, 10);
  if (errno || end == s || *end || value < 1 || value > INT_MAX)
    return false;
  *out = (int)value;
  return true;
}

static const char *validate_panel(const PanelYaml *y, PanelValidated *v, GHashTable *symbols) {
  panel_type type = read_panel_type(y -> type);
  if (type == UNKNOWN_PANEL) return "unknown panel type";
  if (y -> row_index < 0 || y -> column_index < 0 || y -> layer_index < 0)
    return "negative panel index";
  if (!read_span(y -> row_span, &v -> row_span) ||
      !read_span(y -> column_span, &v -> column_span))
    return "panel spans must be positive integers";
  if (y -> row_index > INT_MAX - v -> row_span ||
      y -> column_index > INT_MAX - v -> column_span)
    return "panel extent exceeds integer range";
  bool gauge = type == RADIAL_PRESSURE_PANEL || type == RADIAL_TEMPERATURE_PANEL ||
               type == LINEAR_PRESSURE_PANEL || type == LINEAR_TEMPERATURE_PANEL ||
               type == VERTICAL_LINEAR_PRESSURE_PANEL || type == VERTICAL_LINEAR_TEMPERATURE_PANEL;
  unsigned int expected;
  const InputSlot *slots = panel_inputs(type, &expected);
  bool allowed[INPUT_COUNT] = {false};
  v -> registers_count = expected;
  for (unsigned int i = 0; i < expected; ++i) {
    InputSlot slot = slots[i];
    allowed[slot] = true;
    const char *symbol = input_get(&y -> registers, slot);
    if (!symbol && type == TPMS_PANEL && i >= 12) {
      v -> register_ids[i] = RLAST;
      continue;
    }
    if (!symbol) {
      fprintf(stderr, "missing panel input: %s\n", input_descriptors[slot].name);
      return "missing required panel input";
    }
    gpointer value = g_hash_table_lookup(symbols, symbol);
    if (!value) {
      fprintf(stderr, "undeclared register: %s\n", symbol);
      return "undeclared register reference";
    }
    v -> register_ids[i] = GPOINTER_TO_UINT(value) - 1;
  }
  for (unsigned int i = 0; i < INPUT_COUNT; ++i) {
    if (!allowed[i] && input_get(&y -> registers, i)) {
      fprintf(stderr, "unexpected panel input: %s\n", input_descriptors[i].name);
      return "input not supported by panel type";
    }
  }
  double min = 0, max = 0;
  if (gauge && (!y -> min_value || !y -> max_value ||
      !read_double(y -> min_value, 0, &min) || !read_double(y -> max_value, 0, &max) ||
      min >= max)) return "gauge requires finite min_value < max_value";
  if (y -> output_format && !valid_format(y -> output_format)) return "invalid output_format";
  if (!isfinite(y -> low_warn) || !isfinite(y -> high_warn))
    return "invalid warning threshold";
  /* Validate type-specific fields before assigning concrete panel members. */
  bool text = type == TEXT_PANEL;
  bool tpms = type == TPMS_PANEL;
  if ((!gauge && (y -> min_value || y -> max_value)) ||
      (!gauge && !text && (y -> label || y -> output_format)) ||
      (tpms && y -> units) ||
      (!tpms && (y -> pressure_units || y -> temperature_units)))
    return "parameter not supported by panel type";

  unit_type units = UNKNOWN_UNIT, pressure = UNKNOWN_UNIT, temperature = UNKNOWN_UNIT;
  if (!read_units(y -> units, &units) ||
      !read_units(y -> pressure_units, &pressure) ||
      !read_units(y -> temperature_units, &temperature))
    return "unknown units";

  if (type == GPS_DRIVING_PANEL && y->units && units != MPH && units != KPH)
    return "gps_driving units must be mph or kph";
  v -> type = type; v -> min = min; v -> max = max;
  v -> units = units; v -> pressure = pressure; v -> temperature = temperature;
  return NULL;
}

static const char *construct_panel(const PanelYaml *y, const PanelValidated *v, Panel **out) {
  panel_type type = v -> type;
  double min = v -> min, max = v -> max;
  unit_type units = v -> units, pressure = v -> pressure, temperature = v -> temperature;
  Panel *p = panel_create(type);
  if (!p) return "out of memory";
  *out = p;
  p -> row_index = y -> row_index; p -> column_index = y -> column_index;
  p -> layer_index = y -> layer_index;
  p -> row_span = v -> row_span;
  p -> column_span = v -> column_span;
  p -> border = y -> border;
  p -> low_warn = y -> low_warn;
  p -> high_warn = y -> high_warn;
  p -> data_register_id_count = v -> registers_count;
  for (unsigned int i = 0; i < v -> registers_count; ++i)
    p -> data_register_ids[i] = v -> register_ids[i];
  switch (type) {
  case RADIAL_PRESSURE_PANEL:
  case RADIAL_TEMPERATURE_PANEL: {
    RadialPanel *r = (RadialPanel *)p;
    r -> min = min;
    r -> max = max;
    if (y -> units) r -> units = units;
    if (y -> label) g_strlcpy(r -> label, y -> label, sizeof r -> label);
    if (y -> output_format) g_strlcpy(r -> output_format, y -> output_format, sizeof r -> output_format);
    break;
  }
  case LINEAR_PRESSURE_PANEL:
  case LINEAR_TEMPERATURE_PANEL:
  case VERTICAL_LINEAR_PRESSURE_PANEL:
  case VERTICAL_LINEAR_TEMPERATURE_PANEL: {
    LinearPanel *l = (LinearPanel *)p;
    l -> min = min;
    l -> max = max;
    if (y -> units) l -> units = units;
    if (y -> label) g_strlcpy(l -> label, y -> label, sizeof l -> label);
    if (y -> output_format) g_strlcpy(l -> output_format, y -> output_format, sizeof l -> output_format);
    break;
  }
  case TEXT_PANEL: {
    TextPanel *t = (TextPanel *)p;
    if (y -> units) t -> units = units;
    if (y -> label) g_strlcpy(t -> label, y -> label, sizeof t -> label);
    if (y -> output_format) g_strlcpy(t -> output_format, y -> output_format, sizeof t -> output_format);
    break;
  }
  case GPS_DRIVING_PANEL:
  case GPS_PANEL:
    if (y -> units) ((GPSPanel *)p) -> units = units;
    break;
  case INFO_PANEL:
    if (y -> units) ((InfoPanel *)p) -> units = units;
    break;
  case TPMS_PANEL: {
    TPMSPanel *t = (TPMSPanel *)p;
    if (y -> pressure_units) t -> pressure_units = pressure;
    if (y -> temperature_units) t -> temperature_units = temperature;
    break;
  }
  default:
    return "unknown panel type";
  }
  return NULL;
}

/* Register symbols are case-sensitive ASCII identifiers. */
static bool valid_register_name(const char *name) {
  if (!name || !(g_ascii_isalpha(*name) || *name == '_')) return false;
  for (++name; *name; ++name)
    if (!(g_ascii_isalnum(*name) || *name == '_')) return false;
  return true;
}

bool cyaml_load_configuration(const char *path, Configuration *cfg, gint64 **timeouts) {
  RootYaml *root = NULL;
  cyaml_err_t err = cyaml_load_file(path, &cyaml_config, &root_schema,
                                   (cyaml_data_t **)&root, NULL);
  if (err != CYAML_OK) {
    fprintf(stderr, "%s: %s\n", path, cyaml_strerror(err)); return false;
  }
  unsigned int n = root -> sensors_count, np = root -> panels_count;
  bool ok = false;
  GHashTable *symbols = g_hash_table_new(g_str_hash, g_str_equal);
  Sensor *validated = NULL;
  PanelValidated *pv = NULL;
  gint64 *times = NULL;
  if (!load_appearance(root, cfg, path)) goto cleanup;
  cfg -> logging_default_interval_ms = DEFAULT_LOG_INTERVAL_MS;
  {
    const LoggingYaml *log = &root -> logging;
    if (!read_logging_disabled(log -> default_enabled, &cfg -> logging_default_disabled)) {
      fprintf(stderr, "%s: invalid logging default_enabled (expected true or false)\n", path);
      goto cleanup;
    }
    if (log -> default_interval_ms) {
      const char *s = log -> default_interval_ms;
      char *end;
      errno = 0;
      unsigned long v = strtoul(s, &end, 10);
      if (!g_ascii_isdigit(*s) || errno || *end || v > UINT_MAX) {
        fprintf(stderr, "%s: invalid logging default_interval_ms\n", path);
        goto cleanup;
      }
      cfg -> logging_default_interval_ms = (unsigned int)v;
    }
    if (log -> frames_count) {
      cfg -> logging_frames = calloc(log -> frames_count, sizeof(*cfg -> logging_frames));
      if (!cfg -> logging_frames) goto oom;
    }
    for (unsigned int i = 0; i < log -> frames_count; ++i) {
      const char *s = log -> frames[i].can_id;
      char *end;
      errno = 0;
      unsigned long id = strtoul(s, &end, 16);
      if (!g_ascii_isxdigit(*s) || errno || *end || id > 0x1fffffffUL) {
        fprintf(stderr, "%s: invalid logging CAN ID: %s\n", path, s);
        goto cleanup;
      }
      for (unsigned int j = 0; j < i; ++j) {
        if (cfg -> logging_frames[j].can_id == id) {
          fprintf(stderr, "%s: duplicate logging CAN ID: %s\n", path, s);
          goto cleanup;
        }
      }
      bool disabled;
      if (!read_logging_disabled(log -> frames[i].enabled, &disabled)) {
        fprintf(stderr, "%s: invalid logging enabled for CAN ID %s (expected true or false)\n", path, s);
        goto cleanup;
      }
      cfg -> logging_frames[i] = (LoggingFrame){
        .can_id = (uint32_t)id, .interval_ms = log -> frames[i].interval_ms,
        .disabled = disabled
      };
    }
    cfg -> logging_frame_count = log -> frames_count;
  }
  if (n > RLAST - RZERO) {
    fprintf(stderr, "%s: too many sensor registers (maximum %d)\n", path, RLAST - RZERO);
    goto cleanup;
  }
  validated = calloc(n ? n : 1, sizeof(*validated));
  pv = calloc(np ? np : 1, sizeof(*pv));
  if (!validated || !pv) goto oom;
  for (unsigned int i = 0; i < n; ++i) {
    const char *symbol = root -> sensors[i].reg;
    if (!valid_register_name(symbol) || g_hash_table_contains(symbols, symbol)) {
      fprintf(stderr, "%s: sensors[%u]: invalid or duplicate register symbol: %s\n",
              path, i, symbol);
      goto cleanup;
    }
    /* Store id + 1 so register zero is distinguishable from a missing key. */
    g_hash_table_insert(symbols, root -> sensors[i].reg, GUINT_TO_POINTER(i + 1));
    validated[i].data_register_id = i;
    const char *problem = validate_sensor(&root -> sensors[i], &validated[i]);
    if (problem) {
      fprintf(stderr, "%s: sensors[%u] (%s): %s\n", path, i, root -> sensors[i].name, problem);
      goto cleanup;
    }
  }
  for (unsigned int i = 0; i < np; ++i) {
    const char *problem = validate_panel(&root -> panels[i], &pv[i], symbols);
    if (problem) {
      fprintf(stderr, "%s: panels[%u] (%s): %s\n", path, i, root -> panels[i].type, problem);
      goto cleanup;
    }
  }
  /* Layers at the same anchor share one drawing area. Other rectangles
   * must be disjoint. Extents are exclusive and already range checked. */
  for (unsigned int i = 0; i < np; ++i) {
    const PanelYaml *a = &root -> panels[i];
    for (unsigned int j = 0; j < i; ++j) {
      const PanelYaml *b = &root -> panels[j];
      const char *problem = NULL;
      if (a -> row_index == b -> row_index && a -> column_index == b -> column_index) {
        if (pv[i].row_span != pv[j].row_span || pv[i].column_span != pv[j].column_span)
          problem = "rotation group has inconsistent spans";
        else if (a -> layer_index == b -> layer_index)
          problem = "duplicate layer index in rotation group";
      } else if (a -> row_index < b -> row_index + pv[j].row_span &&
                 b -> row_index < a -> row_index + pv[i].row_span &&
                 a -> column_index < b -> column_index + pv[j].column_span &&
                 b -> column_index < a -> column_index + pv[i].column_span) {
        problem = "panel rectangles overlap";
      }
      if (problem) {
        fprintf(stderr, "%s: panels[%u] and panels[%u]: %s\n", path, j, i, problem);
        goto cleanup;
      }
    }
  }
  /* No runtime objects or register changes until all validation succeeds. */
  cfg -> sensors = calloc(n ? n : 1, sizeof(*cfg -> sensors));
  cfg -> panels = calloc(np ? np : 1, sizeof(*cfg -> panels));
  times = calloc(n ? n : 1, sizeof(*times));
  if (!cfg -> sensors || !cfg -> panels || !times) goto oom;
  for (unsigned int i = 0; i < n; ++i) {
    cfg -> sensors[i] = validated[i];
    cfg -> sensor_count++;
    if (construct_sensor(&root -> sensors[i], &cfg -> sensors[i])) goto oom;
    times[i] = root -> sensors[i].timeout;
  }
  for (unsigned int i = 0; i < np; ++i) {
    cfg -> panel_count++;
    if (construct_panel(&root -> panels[i], &pv[i], &cfg -> panels[i])) goto oom;
    if (!panel_finalize(cfg -> panels[i])) goto oom;
  }
  configuration_apply_style(cfg, cfg->theme);
  *timeouts = times;
  ok = true;
  goto cleanup;
oom:
  fprintf(stderr, "%s: out of memory constructing configuration\n", path);
cleanup:
  if (!ok) free(times);
  free(validated);
  free(pv);
  g_hash_table_destroy(symbols);
  cyaml_free(&cyaml_config, &root_schema, root, 0);
  return ok;
}

/* Backing storage for scalar strings used by the shared wire schema.
 * Arrays and existing strings are borrowed from the runtime configuration. */
typedef struct {
  char id[32], scale[G_ASCII_DTOSTR_BUF_SIZE];
  char raw_min[G_ASCII_DTOSTR_BUF_SIZE];
  char raw_max[G_ASCII_DTOSTR_BUF_SIZE];
  char raw_invalid[G_ASCII_DTOSTR_BUF_SIZE];

} SensorSave;
typedef struct {
  char min[G_ASCII_DTOSTR_BUF_SIZE], max[G_ASCII_DTOSTR_BUF_SIZE];
  char row_span[32], column_span[32];
} PanelSave;

static void export_sensor(const Sensor *s, SensorYaml *y, SensorSave *b) {
  g_snprintf(b -> id, sizeof b -> id, "0x%x", s -> can_id);
  y -> name = s -> name;
  y -> can_id = b -> id;
  y -> can_data_offset = s -> can_data_offset;
  y -> can_data_width = s -> can_data_width;
  y -> reg = s -> register_name;
  y -> timeout = register_get_timeout(s -> data_register_id);
  y -> scale = g_ascii_dtostr(b -> scale, sizeof b -> scale, s -> scale);
  y -> offset = s -> offset;
  if (s->has_raw_min)
    y->raw_min = g_ascii_dtostr(b->raw_min, sizeof b->raw_min, s->raw_min);
  if (s->has_raw_max)
    y->raw_max = g_ascii_dtostr(b->raw_max, sizeof b->raw_max, s->raw_max);
  if (s->has_raw_invalid)
    y->raw_invalid = g_ascii_dtostr(b->raw_invalid, sizeof b->raw_invalid, s->raw_invalid);

  y -> mask = s -> mask;
  y -> is_signed = s -> is_signed;
  y -> little_endian = s -> little_endian;
  y -> multiplexed = s -> multiplexed;
  y -> multiplexer_offset = s -> multiplexer_offset;
  y -> multiplexer_value = s -> multiplexer_value;
  if (s -> n_values) {
    y -> x_values = s -> x_values;
    y -> y_values = s -> y_values;
    y -> x_values_count = y -> y_values_count = (unsigned int)s -> n_values;
  }
}

static bool export_panel(const Panel *p, PanelYaml *y, PanelSave *b,
                         char *const *symbols) {
  y -> type = string_from_panel_type_enum(p -> type);
  y -> row_index = p -> row_index;
  y -> column_index = p -> column_index;
  y -> layer_index = p -> layer_index;
  if (p -> row_span != 1) {
    g_snprintf(b -> row_span, sizeof b -> row_span, "%d", p -> row_span);
    y -> row_span = b -> row_span;
  }
  if (p -> column_span != 1) {
    g_snprintf(b -> column_span, sizeof b -> column_span, "%d", p -> column_span);
    y -> column_span = b -> column_span;
  }
  y -> border = p -> border;
  y -> low_warn = p -> low_warn;
  y -> high_warn = p -> high_warn;
  unsigned int expected;
  const InputSlot *slots = panel_inputs(p -> type, &expected);
  if (p -> data_register_id_count != expected) return false;
  for (unsigned int i = 0; i < expected; ++i) {
    unsigned int id = p -> data_register_ids[i];
    if (p -> type == TPMS_PANEL && i >= 12 && id == RLAST) continue;
    if (id >= RLAST || !symbols[id]) return false;
    input_set(&y -> registers, slots[i], symbols[id]);
  }
  switch (p -> type) {
  case RADIAL_PRESSURE_PANEL:
  case RADIAL_TEMPERATURE_PANEL: {
    const RadialPanel *r = (const RadialPanel *)p;
    y -> min_value = g_ascii_dtostr(b -> min, sizeof b -> min, r -> min);
    y -> max_value = g_ascii_dtostr(b -> max, sizeof b -> max, r -> max);
    y -> label = (char *)r -> label;
    y -> output_format = (char *)r -> output_format;
    y -> units = str_from_unit_enum(r -> units);
    break;
  }
  case LINEAR_PRESSURE_PANEL:
  case LINEAR_TEMPERATURE_PANEL:
  case VERTICAL_LINEAR_PRESSURE_PANEL:
  case VERTICAL_LINEAR_TEMPERATURE_PANEL: {
    const LinearPanel *l = (const LinearPanel *)p;
    y -> min_value = g_ascii_dtostr(b -> min, sizeof b -> min, l -> min);
    y -> max_value = g_ascii_dtostr(b -> max, sizeof b -> max, l -> max);
    y -> label = (char *)l -> label;
    y -> output_format = (char *)l -> output_format;
    y -> units = str_from_unit_enum(l -> units);
    break;
  }
  case TEXT_PANEL: {
    const TextPanel *t = (const TextPanel *)p;
    y -> label = (char *)t -> label;
    y -> output_format = (char *)t -> output_format;
    y -> units = str_from_unit_enum(t -> units);
    break;
  }
  case GPS_DRIVING_PANEL:
  case GPS_PANEL:
    y -> units = str_from_unit_enum(((const GPSPanel *)p) -> units);
    break;
  case INFO_PANEL:
    y -> units = str_from_unit_enum(((const InfoPanel *)p) -> units);
    break;
  case TPMS_PANEL: {
    const TPMSPanel *t = (const TPMSPanel *)p;
    y -> pressure_units = str_from_unit_enum(t -> pressure_units);
    y -> temperature_units = str_from_unit_enum(t -> temperature_units);
    break;
  }
  default:
    return false;
  }
  return true;
}

bool cyaml_write_configuration(FILE *fp, const Configuration *cfg) {
  if (!fp || !cfg || cfg -> sensor_count < 0 || cfg -> panel_count < 0)
    return false;
  RootYaml root = {0};
  const char *style = display_theme_name(cfg->theme);
  if (!style) {
    fprintf(stderr, "YAML export: invalid gauge style\n");
    return false;
  }
  root.style = (char *)style;
  char glow[DISPLAY_STYLE_COUNT][G_ASCII_DTOSTR_BUF_SIZE];
  char blend[DISPLAY_STYLE_COUNT][G_ASCII_DTOSTR_BUF_SIZE];
  AppearanceYaml *wire[DISPLAY_STYLE_COUNT] = {
    [DISPLAY_CLASSIC] = &root.styles.classic,
    [DISPLAY_JAPANESE_VFD] = &root.styles.japanese_vfd,
    [DISPLAY_ANALOG_1970S] = &root.styles.analog_1970s
  };
  for (int i = 0; i < DISPLAY_STYLE_COUNT; ++i) {
    const AppearanceProfile *p = &cfg->profiles[i];
    if (!p->palette || !isfinite(p->glow) || p->glow < 0 || p->glow > 1 ||
        !isfinite(p->background_blend) || p->background_blend < 0 || p->background_blend > 1) {
      fprintf(stderr, "YAML export: invalid appearance profile %s\n", display_theme_name((DisplayTheme)i));
      return false;
    }
    g_ascii_dtostr(glow[i], sizeof glow[i], p->glow);
    g_ascii_dtostr(blend[i], sizeof blend[i], p->background_blend);
    if (cfg->style_profiles) {
      wire[i]->theme = (char *)p->palette->name;
      wire[i]->glow = glow[i];
      wire[i]->background_blend = blend[i];
    }
  }
  if (!cfg->style_profiles) {
    const AppearanceProfile *p = &cfg->profiles[cfg->theme];
    root.theme = (char *)p->palette->name;
    root.glow = glow[cfg->theme];
    if (p->background_blend != DEFAULT_BACKGROUND_BLEND)
      root.background_blend = blend[cfg->theme];
  }
  char default_interval[32];
  char (*logging_ids)[32] = NULL;
  g_snprintf(default_interval, sizeof default_interval, "%u", cfg -> logging_default_interval_ms);
  root.logging.default_interval_ms = default_interval;
  root.logging.default_enabled = cfg -> logging_default_disabled ? "false" : NULL;
  root.logging.frames_count = cfg -> logging_frame_count;
  root.sensors_count = (unsigned int)cfg -> sensor_count;
  root.panels_count = (unsigned int)cfg -> panel_count;
  size_t ns = root.sensors_count ? root.sensors_count : 1;
  size_t np = root.panels_count ? root.panels_count : 1;
  root.sensors = calloc(ns, sizeof *root.sensors);
  root.panels = calloc(np, sizeof *root.panels);
  SensorSave *sb = calloc(ns, sizeof *sb);
  PanelSave *pb = calloc(np, sizeof *pb);
  char *output = NULL;
  size_t length = 0;
  bool ok = false;
  if (!root.sensors || !root.panels || !sb || !pb) {
    fprintf(stderr, "YAML export: out of memory\n");
    goto cleanup;
  }
  if (root.logging.frames_count) {
    root.logging.frames = calloc(root.logging.frames_count, sizeof(*root.logging.frames));
    logging_ids = calloc(root.logging.frames_count, sizeof(*logging_ids));
    if (!root.logging.frames || !logging_ids) goto cleanup;
    for (unsigned int i = 0; i < root.logging.frames_count; ++i) {
      g_snprintf(logging_ids[i], sizeof logging_ids[i], "0x%x", cfg -> logging_frames[i].can_id);
      root.logging.frames[i].can_id = logging_ids[i];
      root.logging.frames[i].interval_ms = cfg -> logging_frames[i].interval_ms;
      root.logging.frames[i].enabled = cfg -> logging_frames[i].disabled ? "false" : NULL;
    }
  }
  char *symbols[RLAST - RZERO] = {0};
  for (unsigned int i = 0; i < root.sensors_count; ++i) {
    const Sensor *sensor = &cfg -> sensors[i];
    unsigned int id = sensor -> data_register_id;
    if (id >= RLAST || symbols[id] || !valid_register_name(sensor -> register_name)) {
      fprintf(stderr, "YAML export: invalid sensor register at index %u\n", i);
      goto cleanup;
    }
    symbols[id] = sensor -> register_name;
    export_sensor(sensor, &root.sensors[i], &sb[i]);
  }
  for (unsigned int i = 0; i < root.panels_count; ++i) {
    if (!export_panel(cfg -> panels[i], &root.panels[i], &pb[i], symbols)) {
      fprintf(stderr, "YAML export: invalid panel type or register at index %u\n", i);
      goto cleanup;
    }
  }
  cyaml_err_t err = cyaml_save_data(&output, &length, &cyaml_config,
      cfg->style_profiles ? &root_schema : &flat_root_schema,
      (const cyaml_data_t *)&root, 0);
  if (err != CYAML_OK) {
    fprintf(stderr, "YAML export: %s\n", cyaml_strerror(err));
    goto cleanup;
  }
  ok = fwrite(output, 1, length, fp) == length && fflush(fp) == 0;
  if (!ok) fprintf(stderr, "YAML export: output write failed\n");
cleanup:
  if (output) cyaml_config.mem_fn(cyaml_config.mem_ctx, output, 0);
  free(root.logging.frames);
  free(logging_ids);
  free(root.sensors);
  free(root.panels);
  free(sb);
  free(pb);
  return ok;
}
