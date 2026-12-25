#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include "can-decode.h"
#include "sensor.h"
#include "registers.h"
#include "candinista.h"
#include "panel_specs.h"
#include "cairo-misc.h"

static void test_raw_limits(void) {
    Sensor s = {0};
    g_assert_true(sensor_raw_valid(&s, 65535));
    s.has_raw_min = s.has_raw_max = true;
    s.raw_min = 400; s.raw_max = 4600;
    g_assert_true(sensor_raw_valid(&s, 400));
    g_assert_true(sensor_raw_valid(&s, 4600));
    g_assert_false(sensor_raw_valid(&s, 399));
    g_assert_false(sensor_raw_valid(&s, 5023));
    s.has_raw_min = s.has_raw_max = false;
    s.has_raw_invalid = true; s.raw_invalid = 65535;
    g_assert_false(sensor_raw_valid(&s, 65535));
    g_assert_true(sensor_raw_valid(&s, 0));
    s.raw_invalid = 0;
    g_assert_false(sensor_raw_valid(&s, 0));
}

static void test_sensor(void) {
    Sensor s = {.can_data_offset = 1, .can_data_width = 2, .scale = 1};
    struct can_frame frame = {.len = 3, .data = {0, 0x12, 0x34}};
    double value = 0;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, 4660);
    s.little_endian = 1;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, 13330);
    s.little_endian = 0;
    s.is_signed = true;
    frame.data[1] = 0xff;
    frame.data[2] = 0xfe;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, -2);
    s.scale = 2;
    s.offset = 3;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, -1);
    s.is_signed = false;
    s.can_data_width = 4;
    frame.len = 5;
    frame.data[1] = frame.data[2] = frame.data[3] = frame.data[4] = 0xff;
    s.scale = 1;
    s.offset = 0;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, 4294967295.0);
    s.is_signed = true;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, -1);
    if (!g_test_subprocess()) {
        g_test_trap_subprocess(NULL, 0, 0);
        g_test_trap_assert_passed();
        g_test_trap_assert_stderr("*width 4 or offset 1*width 4 or offset -1*width 5 or offset 0*");
        return;
    }
    frame.len = 4;
    g_assert_false(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, -1);
    s.can_data_offset = -1;
    g_assert_false(sensor_decode(&s, &frame, &value));
    s.can_data_offset = 0;
    s.can_data_width = 5;
    g_assert_false(sensor_decode(&s, &frame, &value));
}

static void test_interpolation(void) {
    double x[] = {20, 10, 0}, y[] = {100, 40, 0};
    const double invalid[] = {0, 2, 1}, duplicate[] = {0, 1, 1};
    g_assert_true(interpolation_validate(x, 3));
    g_assert_false(interpolation_validate(invalid, 3));
    g_assert_false(interpolation_validate(duplicate, 3));
    interpolation_array_sort(x, y, 3);
    g_assert_true(interpolation_validate(x, 3));
    g_assert_cmpfloat(linear_interpolate(-1, x, y, 3), ==, 0);
    g_assert_cmpfloat(linear_interpolate(10, x, y, 3), ==, 40);
    g_assert_cmpfloat(linear_interpolate(15, x, y, 3), ==, 70);
    g_assert_cmpfloat(linear_interpolate(21, x, y, 3), ==, 100);
    g_assert_true(isnan(linear_interpolate(NAN, x, y, 3)));
    Sensor s = {.can_data_width = 1, .x_values = x, .y_values = y,
                .n_values = 3, .scale = 2, .offset = 1};
    struct can_frame frame = {.len = 1, .data = {15}};
    double value;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, 141);
}

static void test_registers(void) {
    const unsigned int ids[] = {1, 2};
    double values[] = {10, 20}, out[] = {-1, -1};
    guint64 revision = 99, previous;
    g_assert_cmpint(register_read_group_revision(ids, 2, out, &revision), ==, STALE);
    g_assert_cmpuint(revision, ==, 0);
    g_assert_cmpfloat(out[0], ==, -1);
    register_write_group(ids, 2, values);
    g_assert_cmpint(register_read_group_revision(ids, 2, out, &revision), ==, VALID);
    g_assert_cmpfloat(out[0], ==, 10);
    g_assert_cmpfloat(out[1], ==, 20);
    g_assert_cmpuint(revision, >, 0);
    previous = revision;
    register_write_group(ids, 2, values);
    g_assert_cmpint(register_read_group_revision(ids, 2, out, &revision), ==, VALID);
    g_assert_cmpuint(revision, ==, previous);
    values[1] = 21;
    register_write_group(ids, 2, values);
    g_assert_cmpint(register_read_group_revision(ids, 2, out, &revision), ==, VALID);
    g_assert_cmpuint(revision, >, previous);
    g_assert_cmpfloat(out[1], ==, 21);
    const unsigned int invalid[] = {1, RLAST};
    values[0] = 99;
    register_write_group(invalid, 2, values);
    g_assert_cmpint(register_read(1, out), ==, VALID);
    g_assert_cmpfloat(out[0], ==, 10);
    register_set_timeout(1, 1);
    g_usleep(1000);
    g_assert_cmpint(register_read_group(ids, 2, out), ==, TIMEOUT);
    g_assert_cmpfloat(out[0], ==, 10);
    register_set_timeout(1, 0);
    g_assert_cmpint(register_read_group(ids, 2, out), ==, VALID);
}

static void test_mask(void) {
    Sensor s = {.can_data_offset = 7, .can_data_width = 1,
                .scale = 1, .mask = 7};
    struct can_frame frame = {.can_id = 0x401, .len = 8};
    double value;
    for (unsigned int raw = 0; raw < 256; raw++) {
        frame.data[7] = raw;
        g_assert_true(sensor_decode(&s, &frame, &value));
        g_assert_cmpfloat(value, ==, raw & 7);
    }
    s.mask = 0;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, 255);
    s.mask = 7;
    s.scale = 2;
    s.offset = 1;
    frame.data[7] = 0xfc;
    g_assert_true(sensor_decode(&s, &frame, &value));
    g_assert_cmpfloat(value, ==, 9);
}

static void test_can_frame(void) {
    Sensor sensors[] = {
        {.can_id=0x401, .can_data_offset=7, .can_data_width=1,
         .scale=1, .mask=7, .data_register_id=20},
        {.can_id=0x77e, .can_data_offset=1, .can_data_width=2,
         .scale=1, .data_register_id=21, .multiplexed=true, .multiplexer_value=1},
        {.can_id=0x77e, .can_data_offset=3, .can_data_width=1,
         .scale=1, .data_register_id=22, .multiplexed=true, .multiplexer_value=1},
        {.can_id=0x77e, .can_data_offset=1, .can_data_width=2,
         .scale=1, .data_register_id=23, .multiplexed=true, .multiplexer_value=2},
        {.can_id=0x77e, .can_data_offset=3, .can_data_width=1,
         .scale=1, .data_register_id=24, .multiplexed=true, .multiplexer_value=2},
    };
    Configuration config = {.sensors=sensors, .sensor_count=G_N_ELEMENTS(sensors),
        .sensor_hash_table=g_hash_table_new(g_direct_hash, g_direct_equal)};
    g_hash_table_insert(config.sensor_hash_table, GINT_TO_POINTER(0x401), &sensors[0]);
    g_hash_table_insert(config.sensor_hash_table, GINT_TO_POINTER(0x77e), &sensors[1]);
    struct can_frame frame = {.can_id=0x401, .len=8, .data={[7]=0xfc}};
    double value, out[2];
    const unsigned int left[] = {21,22}, right[] = {23,24};
    guint64 revision, previous;
    g_assert_true(can_process_frame(&config, &frame));
    g_assert_cmpint(register_read(20, &value), ==, VALID);
    g_assert_cmpfloat(value, ==, 4);
    frame = (struct can_frame){.can_id=0x77e, .len=8, .data={1,0,150,23}};
    g_assert_true(can_process_frame(&config, &frame));
    g_assert_cmpint(register_read_group_revision(left, 2, out, &previous), ==, VALID);
    g_assert_cmpfloat(out[0], ==, 150);
    g_assert_cmpfloat(out[1], ==, 23);
    g_assert_cmpint(register_read_group(right, 2, out), ==, STALE);
    frame.data[0]=2; frame.data[2]=154; frame.data[3]=24;
    g_assert_true(can_process_frame(&config, &frame));
    g_assert_cmpint(register_read_group(right, 2, out), ==, VALID);
    g_assert_cmpfloat(out[0], ==, 154);
    g_assert_cmpfloat(out[1], ==, 24);
    frame.data[0]=3;
    can_process_frame(&config, &frame);
    frame.can_id=0x123;
    g_assert_false(can_process_frame(&config, &frame));
    frame.can_id=0x77e | CAN_RTR_FLAG;
    g_assert_false(can_process_frame(&config, &frame));
    frame.can_id=0x77e | CAN_ERR_FLAG;
    g_assert_false(can_process_frame(&config, &frame));
    if (g_test_subprocess()) {
        frame.can_id=0x77e; frame.data[0]=1; frame.data[2]=99; frame.len=3;
        g_assert_false(can_process_frame(&config, &frame));
    } else {
        g_test_trap_subprocess(NULL, 0, 0);
        g_test_trap_assert_passed();
        g_test_trap_assert_stderr("*width 1 or offset 3*");
    }
    g_assert_cmpint(register_read_group_revision(left, 2, out, &revision), ==, VALID);
    g_assert_cmpuint(revision, ==, previous);
    g_assert_cmpfloat(out[0], ==, 150);
    g_assert_cmpfloat(out[1], ==, 23);
    g_assert_cmpint(register_read_group(right, 2, out), ==, VALID);
    g_assert_cmpfloat(out[0], ==, 154);
    g_assert_cmpfloat(out[1], ==, 24);
    /* Invalid samples must not discard valid siblings in the same frame. */
    sensors[2].has_raw_invalid = true;
    sensors[2].raw_invalid = 255;
    frame = (struct can_frame){.can_id=0x77e, .len=8, .data={1,0,151,255}};
    g_assert_true(can_process_frame(&config, &frame));
    g_assert_cmpint(register_read(21, &value), ==, VALID);
    g_assert_cmpfloat(value, ==, 151);
    g_assert_cmpint(register_read(22, &value), ==, INVALID);
    g_assert_cmpint(register_read_group(left, 2, out), ==, INVALID);
    g_assert_cmpint(register_read_group_partial(left, 2, out, NULL), ==, INVALID);
    g_assert_cmpfloat(out[0], ==, 151);
    g_assert_true(isnan(out[1]));
    register_set_timeout(22, 1);
    g_usleep(1000);
    g_assert_cmpint(register_read(22, &value), ==, TIMEOUT);
    g_assert_true(isnan(value));
    register_set_timeout(22, 0);
    frame.data[3] = 24;
    g_assert_true(can_process_frame(&config, &frame));
    g_assert_cmpint(register_read_group(left, 2, out), ==, VALID);
    g_assert_cmpfloat(out[1], ==, 24);
    g_hash_table_destroy(config.sensor_hash_table);
}

static void test_logging_yaml(void) {
    GError *error = NULL;
    gchar *directory = g_dir_make_tmp("candinista-logging-XXXXXX", &error);
    g_assert_no_error(error);
    g_assert_nonnull(directory);
    gchar *path = g_build_filename(directory, "config.yaml", NULL);
    gchar *saved = g_build_filename(directory, "saved.yaml", NULL);
    const char *sensor =
        "sensors:\n"
        "- name: Test sensor\n"
        "  can_id: 0x123\n"
        "  can_data_offset: 0\n"
        "  can_data_width: 1\n"
        "  register: TEST_SENSOR\n"
        "panels: []\n";
    const char *old_logging =
        "logging:\n"
        "  default_interval_ms: 100\n"
        "  frames:\n"
        "  - can_id: 0x123\n"
        "    interval_ms: 20\n";
    const char *new_logging =
        "logging:\n"
        "  default_enabled: false\n"
        "  default_interval_ms: 100\n"
        "  frames:\n"
        "  - can_id: 0x123\n"
        "    interval_ms: 20\n"
        "  - can_id: 0x456\n"
        "    interval_ms: 0\n"
        "    enabled: false\n"
        "  - can_id: 0x789\n"
        "    interval_ms: 50\n"
        "    enabled: true\n";
    gchar *yaml = g_strconcat(old_logging, sensor, NULL);
    g_assert_true(g_file_set_contents(path, yaml, -1, &error));
    g_assert_no_error(error);
    g_free(yaml);
    Configuration *config = configuration_load(path);
    g_assert_nonnull(config);
    g_assert_false(config->logging_default_disabled);
    g_assert_cmpuint(config->logging_default_interval_ms, ==, 100);
    g_assert_cmpuint(config->logging_frame_count, ==, 1);
    g_assert_false(config->logging_frames[0].disabled);
    configuration_free(config);

    yaml = g_strconcat(new_logging, sensor, NULL);
    g_assert_true(g_file_set_contents(path, yaml, -1, &error));
    g_assert_no_error(error);
    g_free(yaml);
    config = configuration_load(path);
    g_assert_nonnull(config);
    g_assert_true(config->logging_default_disabled);
    g_assert_cmpuint(config->logging_frame_count, ==, 3);
    g_assert_false(config->logging_frames[0].disabled);
    g_assert_true(config->logging_frames[1].disabled);
    g_assert_cmpuint(config->logging_frames[1].interval_ms, ==, 0);
    g_assert_false(config->logging_frames[2].disabled);
    FILE *fp = fopen(saved, "w");
    g_assert_nonnull(fp);
    g_assert_true(configuration_save(fp, config));
    g_assert_cmpint(fclose(fp), ==, 0);
    configuration_free(config);
    config = configuration_load(saved);
    g_assert_nonnull(config);
    g_assert_true(config->logging_default_disabled);
    g_assert_cmpuint(config->logging_frame_count, ==, 3);
    g_assert_false(config->logging_frames[0].disabled);
    g_assert_true(config->logging_frames[1].disabled);
    g_assert_false(config->logging_frames[2].disabled);
    configuration_free(config);

    yaml = g_strconcat("logging:\n  default_enabled: maybe\n", sensor, NULL);
    g_assert_true(g_file_set_contents(path, yaml, -1, &error));
    g_assert_no_error(error);
    g_free(yaml);
    g_assert_null(configuration_load(path));
    yaml = g_strconcat("logging:\n  frames:\n  - can_id: 123"
                       "\n    interval_ms: 0\n    enabled: maybe\n", sensor, NULL);
    g_assert_true(g_file_set_contents(path, yaml, -1, &error));
    g_assert_no_error(error);
    g_free(yaml);
    g_assert_null(configuration_load(path));
    g_remove(path);
    g_remove(saved);
    g_rmdir(directory);
    g_free(path);
    g_free(saved);
    g_free(directory);
}

static void test_appearance_yaml(void) {
    GError *error = NULL;
    gchar *directory = g_dir_make_tmp("candinista-appearance-XXXXXX", &error);
    g_assert_no_error(error);
    g_assert_nonnull(directory);
    gchar *path = g_build_filename(directory, "config.yaml", NULL);
    gchar *saved = g_build_filename(directory, "saved.yaml", NULL);
    const char *body =
        "sensors:\n"
        "- name: Test sensor\n"
        "  can_id: 0x123\n"
        "  can_data_offset: 0\n"
        "  can_data_width: 1\n"
        "  register: TEST_SENSOR\n"
        "panels:\n"
        "- type: text\n"
        "  foreground_color: 0x123456\n"
        "  background_color: 0x654321\n"
        "  timeout_warn_color: 0x000000\n"
        "  low_warn_color: 0x001122\n"
        "  high_warn_color: 0x334455\n"
        "  registers:\n"
        "    value: TEST_SENSOR\n";
    const struct {
        const char *yaml;
        DisplayTheme style;
        const char *palette;
        double blend, glow;
    } cases[] = {
        {"", DISPLAY_CLASSIC, NULL, 1, 0.15},
        {"theme: classic\n", DISPLAY_CLASSIC, NULL, 1, 0.15},
        {"theme: japanese_vfd\n", DISPLAY_JAPANESE_VFD, NULL, 1, 0.15},
        {"theme: analog_1970s\n", DISPLAY_ANALOG_1970S, NULL, 1, 0.15},
        {"style: analog_1970s\n", DISPLAY_ANALOG_1970S, NULL, 1, 0.15},
        {"theme: amber\n", DISPLAY_CLASSIC, "amber", 1, 0.15},
        {"theme: green\nstyle: japanese_vfd\n", DISPLAY_JAPANESE_VFD, "green", 1, 0.15},
        {"theme: red\nstyle: analog_1970s\nbackground_blend: 0.5\n", DISPLAY_ANALOG_1970S, "red", 0.5, 0.15},
        {"theme: white\nstyle: classic\nbackground_blend: 1\n", DISPLAY_CLASSIC, "white", 1, 0.15},
        {"theme: ice_blue\nstyle: japanese_vfd\nbackground_blend: 0\nglow: 0.4\n", DISPLAY_JAPANESE_VFD, "ice_blue", 0, 0.4},
        {"theme: japanese_vfd\nbackground_blend: 0.25\n", DISPLAY_JAPANESE_VFD, NULL, 0.25, 0.15},
    };
    for (size_t i = 0; i < G_N_ELEMENTS(cases); ++i) {
        gchar *yaml = g_strconcat(cases[i].yaml, body, NULL);
        g_assert_true(g_file_set_contents(path, yaml, -1, &error));
        g_assert_no_error(error);
        g_free(yaml);
        Configuration *config = configuration_load(path);
        g_assert_nonnull(config);
        const ColorTheme *palette = cases[i].palette ? color_theme_get(cases[i].palette) :
            appearance_default_palette(cases[i].style);
        g_assert_cmpint(config->theme, ==, cases[i].style);
        g_assert_true(config->profiles[config->theme].palette == palette);
        g_assert_cmpint(config->panel_count, ==, 1);
        g_assert_cmpint(config->panels[0]->theme, ==, cases[i].style);
        /* Legacy color fields are ignored; rendering uses the shared palette. */
        g_assert_true(config->panels[0]->color_theme == palette);
        g_assert_cmpfloat(config->profiles[config->theme].background_blend, ==, cases[i].blend);
        g_assert_cmpfloat(config->panels[0]->background_blend, ==, cases[i].blend);
        g_assert_cmpfloat(config->profiles[config->theme].glow, ==, cases[i].glow);
        g_assert_cmpfloat(config->panels[0]->glow, ==, cases[i].glow);
        g_assert_cmphex(theme_foreground(config->panels[0]), ==, palette->foreground);
        g_assert_false(config->style_profiles);
        for (int j = 0; j < DISPLAY_STYLE_COUNT; ++j) {
            configuration_apply_style(config, (DisplayTheme)j);
            g_assert_cmpint(config->theme, ==, j);
            g_assert_true(config->panels[0]->color_theme == palette);
            g_assert_cmpfloat(config->panels[0]->background_blend, ==, cases[i].blend);
            g_assert_cmpfloat(config->panels[0]->glow, ==, cases[i].glow);
        }
        configuration_apply_style(config, cases[i].style);
        FILE *fp = fopen(saved, "w");
        g_assert_nonnull(fp);
        g_assert_true(configuration_save(fp, config));
        g_assert_cmpint(fclose(fp), ==, 0);
        configuration_free(config);

        gchar *output = NULL;
        g_assert_true(g_file_get_contents(saved, &output, NULL, &error));
        g_assert_no_error(error);
        gchar *theme = g_strdup_printf("theme: %s", palette->name);
        gchar *style = g_strdup_printf("style: %s", display_theme_name(cases[i].style));
        g_assert_nonnull(strstr(output, theme));
        g_assert_nonnull(strstr(output, style));
        g_free(theme);
        g_free(style);
        g_assert_null(strstr(output, "foreground_color:"));
        g_assert_null(strstr(output, "background_color:"));
        g_assert_null(strstr(output, "timeout_warn_color:"));
        g_assert_null(strstr(output, "low_warn_color:"));
        g_assert_null(strstr(output, "high_warn_color:"));
        if (cases[i].blend == DEFAULT_BACKGROUND_BLEND)
            g_assert_null(strstr(output, "background_blend:"));
        else
            g_assert_nonnull(strstr(output, "background_blend:"));
        g_free(output);
        config = configuration_load(saved);
        g_assert_nonnull(config);
        g_assert_cmpint(config->theme, ==, cases[i].style);
        g_assert_true(config->profiles[config->theme].palette == palette);
        g_assert_true(config->panels[0]->color_theme == palette);
        g_assert_cmpfloat(config->profiles[config->theme].background_blend, ==, cases[i].blend);
        g_assert_cmpfloat(config->panels[0]->background_blend, ==, cases[i].blend);
        g_assert_cmpfloat(config->profiles[config->theme].glow, ==, cases[i].glow);
        g_assert_cmpfloat(config->panels[0]->glow, ==, cases[i].glow);
        configuration_free(config);
    }
    /* Explicit profiles round trip; partial profiles inherit the root
     * settings (or the renderer's own palette if no root palette exists). */
    const struct {
        const char *yaml;
        const char *palettes[DISPLAY_STYLE_COUNT];
        double blends[DISPLAY_STYLE_COUNT], glows[DISPLAY_STYLE_COUNT];
    } profiles[] = {
        {
            "style: japanese_vfd\nstyles:\n"
            "  classic:\n    theme: amber\n    background_blend: 0\n    glow: 0\n"
            "  japanese_vfd:\n    theme: teal\n    background_blend: 1\n    glow: 0.15\n"
            "  analog_1970s:\n    theme: ivory\n    background_blend: 0.25\n    glow: 0\n",
            {"amber", "teal", "ivory"}, {0, 1, 0.25}, {0, 0.15, 0}
        },
        {
            "style: japanese_vfd\ntheme: green\nbackground_blend: 0.5\nglow: 0.2\n"
            "styles:\n  analog_1970s:\n    theme: ivory\n    glow: 0\n",
            {"green", "green", "ivory"}, {0.5, 0.5, 0.5}, {0.2, 0.2, 0}
        },
        {
            "style: japanese_vfd\nstyles:\n  japanese_vfd:\n    background_blend: 0.2\n",
            {"amber", "teal", "ivory"}, {1, 0.2, 1}, {0.15, 0.15, 0.15}
        },
    };
    for (size_t i = 0; i < G_N_ELEMENTS(profiles); ++i) {
        gchar *yaml = g_strconcat(profiles[i].yaml, body,
            "- type: text\n  layer_index: 1\n  registers:\n    value: TEST_SENSOR\n", NULL);
        g_assert_true(g_file_set_contents(path, yaml, -1, &error));
        g_assert_no_error(error);
        g_free(yaml);
        Configuration *config = configuration_load(path);
        g_assert_nonnull(config);
        for (int roundtrip = 0; roundtrip < 2; ++roundtrip) {
            g_assert_true(config->style_profiles);
            g_assert_cmpint(config->theme, ==, DISPLAY_JAPANESE_VFD);
            g_assert_cmpint(config->panel_count, ==, 2);
            const int order[] = {DISPLAY_JAPANESE_VFD, DISPLAY_ANALOG_1970S,
                                 DISPLAY_CLASSIC, DISPLAY_JAPANESE_VFD};
            for (size_t k = 0; k < G_N_ELEMENTS(order); ++k) {
                int style = order[k];
                const ColorTheme *palette = color_theme_get(profiles[i].palettes[style]);
                configuration_apply_style(config, (DisplayTheme)style);
                g_assert_cmpint(config->theme, ==, style);
                for (int j = 0; j < config->panel_count; ++j) {
                    Panel *panel = config->panels[j];
                    g_assert_cmpint(panel->theme, ==, style);
                    g_assert_true(panel->color_theme == palette);
                    g_assert_cmpfloat(panel->background_blend, ==, profiles[i].blends[style]);
                    g_assert_cmpfloat(panel->glow, ==, profiles[i].glows[style]);
                    g_assert_cmphex(panel_theme_rgb(panel, COLOR_BACKGROUND), ==,
                        color_background_blend(palette->background, profiles[i].blends[style]));
                }
            }
            if (!roundtrip) {
                FILE *fp = fopen(saved, "w");
                g_assert_nonnull(fp);
                g_assert_true(configuration_save(fp, config));
                g_assert_cmpint(fclose(fp), ==, 0);
                configuration_free(config);
                gchar *output = NULL;
                g_assert_true(g_file_get_contents(saved, &output, NULL, &error));
                g_assert_no_error(error);
                g_assert_nonnull(strstr(output, "styles:"));
                g_assert_nonnull(strstr(output, "classic:"));
                g_assert_nonnull(strstr(output, "japanese_vfd:"));
                g_assert_nonnull(strstr(output, "analog_1970s:"));
                g_free(output);
                config = configuration_load(saved);
                g_assert_nonnull(config);
            }
        }
        configuration_free(config);
    }
    const char *invalid[] = {
        "theme: purple\n",
        "theme: amber\nstyle: purple\n",
        "theme: japanese_vfd\nstyle: classic\n",
        "styles: []\n",
        "styles:\n  other:\n    theme: amber\n",
        "styles:\n  classic: amber\n",
        "styles:\n  classic:\n    style: japanese_vfd\n",
        "styles:\n  classic:\n    theme: japanese_vfd\n",
        "styles:\n  analog_1970s:\n    theme: purple\n",
        "styles:\n  japanese_vfd:\n    background_blend: -0.1\n",
        "styles:\n  analog_1970s:\n    glow: 1.1\n",
        "styles:\n  classic:\n    glow: nan\n",
        "background_blend: -0.1\n",
        "background_blend: 1.1\n",
        "background_blend: nan\n",
        "background_blend: inf\n",
        "background_blend: invalid\n",
        "background_blend: \"\"\n",
    };
    for (size_t i = 0; i < G_N_ELEMENTS(invalid); ++i) {
        gchar *yaml = g_strconcat(invalid[i], body, NULL);
        g_assert_true(g_file_set_contents(path, yaml, -1, &error));
        g_assert_no_error(error);
        g_free(yaml);
        g_assert_null(configuration_load(path));
    }
    g_remove(path);
    g_remove(saved);
    g_rmdir(directory);
    g_free(path);
    g_free(saved);
    g_free(directory);
}

/* No display server needed; render into an image surface using real Cairo. */
static unsigned int pixel(cairo_surface_t *surface, int x, int y) {
    unsigned int rgb;
    cairo_surface_flush(surface);
    memcpy(&rgb, cairo_image_surface_get_data(surface) +
           y * cairo_image_surface_get_stride(surface) + 4*x, sizeof rgb);
    return rgb & 0xffffffu;
}

static void test_palette_render(void) {
    Panel *legacy = panel_create(TEXT_PANEL);
    g_assert_nonnull(legacy);
    const unsigned int backgrounds[] = {0x181208, 0x071310, 0x090909};
    for (DisplayTheme style = DISPLAY_CLASSIC; style <= DISPLAY_ANALOG_1970S; ++style) {
        legacy->theme = style;
        legacy->color_theme = appearance_default_palette(style);
        const double blends[] = {1, 0.5, 0};
        for (size_t k=0; k<G_N_ELEMENTS(blends); ++k) {
            legacy->background_blend = blends[k];
            cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24,30,30);
            cairo_t *cr = cairo_create(surface);
            draw_panel_background(cr, legacy, 30, 30);
            g_assert_cmphex(pixel(surface,0,0), ==, color_background_blend(backgrounds[style], blends[k]));
            cairo_destroy(cr);
            cairo_surface_destroy(surface);
        }
    }
    panel_destroy(legacy);
    const char *palettes[] = {"amber", "green", "red", "white", "ice_blue", "teal", "ivory"};
    const panel_type types[] = {
        RADIAL_PRESSURE_PANEL, RADIAL_TEMPERATURE_PANEL, LINEAR_PRESSURE_PANEL,
        LINEAR_TEMPERATURE_PANEL, VERTICAL_LINEAR_PRESSURE_PANEL,
        VERTICAL_LINEAR_TEMPERATURE_PANEL, TEXT_PANEL, INFO_PANEL, GPS_PANEL,
        GPS_DRIVING_PANEL, TPMS_PANEL
    };
    const int w = 420, h = 300;
    for (size_t i = 0; i < G_N_ELEMENTS(palettes); i++) {
        const ColorTheme *palette = color_theme_get(palettes[i]);
        for (DisplayTheme style = DISPLAY_CLASSIC; style <= DISPLAY_ANALOG_1970S; style++) {
            for (size_t j = 0; j < G_N_ELEMENTS(types); j++) {
                Panel *p = panel_create(types[j]);
                g_assert_nonnull(p);
                p->theme = style;
                p->color_theme = palette;
                p->border = true;
                p->low_warn = 2;
                p->high_warn = 8;
                PanelValue reading = {.value=9,
                    .available=true, .state=VALID,
                    .color_role=panel_value_role(p, 9, VALID)};
                bool scalar = true;
                switch (p->type) {
                case RADIAL_PRESSURE_PANEL: case RADIAL_TEMPERATURE_PANEL: {
                    RadialPanel *r = (RadialPanel *)p;
                    r->min=0; r->max=10; r->sample=reading;
                    strcpy(r->label,"Test"); strcpy(r->output_format,"%.1f");
                    break;
                }
                case LINEAR_PRESSURE_PANEL: case LINEAR_TEMPERATURE_PANEL:
                case VERTICAL_LINEAR_PRESSURE_PANEL: case VERTICAL_LINEAR_TEMPERATURE_PANEL: {
                    LinearPanel *l = (LinearPanel *)p;
                    l->min=0; l->max=10; l->sample=reading;
                    strcpy(l->label,"Test"); strcpy(l->output_format,"%.1f");
                    break;
                }
                case TEXT_PANEL: {
                    TextPanel *t = (TextPanel *)p;
                    t->sample=reading; strcpy(t->label,"Test"); strcpy(t->output_format,"%.1f");
                    break;
                }
                case GPS_PANEL: case GPS_DRIVING_PANEL: {
                    scalar=false;
                    GPSPanel *g = (GPSPanel *)p;
                    p->data_register_id_count=17;
                    for (size_t k=0;k<17;k++) g->samples[k]=reading;
                    g->samples[5].value=4;
                    g->samples[6].value=45;
                    g->time_available=true;
                    strcpy(g->local_time,"24-12-2026  10:20:30");
                    strcpy(g->utc_time,"10:20");
                    break;
                }
                case TPMS_PANEL: {
                    scalar=false;
                    TPMSPanel *t = (TPMSPanel *)p;
                    for (size_t k=0;k<4;k++) {
                        t->samples[k]=(TPMSSample){.pressure=30,.temperature=25,
                            .battery_voltage=3,.available=true,.state=VALID,
                            .color_role=COLOR_FOREGROUND,
                            .leak_available=true,.leak=k == 0};
                    }
                    break;
                }
                case INFO_PANEL:
                    scalar=false;
                    strcpy(((InfoPanel *)p)->lines[0],"Info");
                    break;
                default:
                    g_assert_not_reached();
                }
                g_assert_true(panel_finalize(p));
                g_assert_cmpfloat(p->background_blend, ==, DEFAULT_BACKGROUND_BLEND);
                const double blends[] = {DEFAULT_BACKGROUND_BLEND, 0.5, 0.0};
                for (size_t k = 0; k < G_N_ELEMENTS(blends); ++k) {
                    p->background_blend = blends[k];
                    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24,w,h);
                    cairo_t *cr = cairo_create(surface);
                    p->vtable->draw(NULL, cr, w, h, &p);
                    g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);
                    g_assert_cmphex(pixel(surface,0,0), ==,
                        color_background_blend(palette->background, blends[k]));
                    g_assert_cmphex(panel_theme_rgb(p, COLOR_FOREGROUND), ==, palette->foreground);
                    g_assert_cmphex(panel_theme_rgb(p, COLOR_INACTIVE), ==, palette->inactive);
                    if (scalar) {
                        g_assert_cmphex(pixel(surface,w/2,3), ==, palette->high_warning);
                        g_assert_cmphex(panel_theme_rgb(p, COLOR_UNAVAILABLE), ==, palette->unavailable);
                    }
                    cairo_destroy(cr);
                    cairo_surface_destroy(surface);
                }
                panel_destroy(p);
            }
        }
    }
}

static void test_palette_tpms_threshold(void) {
    TPMSPanel *t = (TPMSPanel *)panel_create(TPMS_PANEL);
    g_assert_nonnull(t);
    Panel *p = &t->base;
    p->color_theme = color_theme_get("amber");
    p->low_warn = 2.0; p->high_warn = 3.0;
    p->data_register_id_count = 3;
    t->pressure_units = PSI;
    for (unsigned int i=0;i<3;i++) p->data_register_ids[i]=100+i;
    double values[] = {2.5,25,3.0};
    register_write_group(p->data_register_ids, 3, values);
    g_assert_true(panel_update(p));
    g_assert_cmpint(t->samples[0].color_role, ==, COLOR_FOREGROUND);
    values[0]=1.9;
    register_write_group(p->data_register_ids, 3, values);
    g_assert_true(panel_update(p));
    g_assert_cmpint(t->samples[0].color_role, ==, COLOR_LOW_WARNING);
    values[0]=3.1;
    register_write_group(p->data_register_ids, 3, values);
    g_assert_true(panel_update(p));
    g_assert_cmpint(t->samples[0].color_role, ==, COLOR_HIGH_WARNING);
    panel_destroy(p);
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/core/raw_limits", test_raw_limits);
    g_test_add_func("/core/sensor", test_sensor);
    g_test_add_func("/core/interpolation", test_interpolation);
    g_test_add_func("/core/registers", test_registers);
    g_test_add_func("/core/mask", test_mask);
    g_test_add_func("/core/can_frame", test_can_frame);
    g_test_add_func("/core/logging_yaml", test_logging_yaml);
    g_test_add_func("/core/appearance_yaml", test_appearance_yaml);
    g_test_add_func("/core/palette_render", test_palette_render);
    g_test_add_func("/core/palette_tpms_threshold", test_palette_tpms_threshold);
    return g_test_run();
}
