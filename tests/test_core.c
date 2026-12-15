#include <glib.h>
#include <math.h>
#include "can-decode.h"
#include "sensor.h"
#include "registers.h"
#include "candinista.h"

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

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/core/raw_limits", test_raw_limits);
    g_test_add_func("/core/sensor", test_sensor);
    g_test_add_func("/core/interpolation", test_interpolation);
    g_test_add_func("/core/registers", test_registers);
    g_test_add_func("/core/mask", test_mask);
    g_test_add_func("/core/can_frame", test_can_frame);
    return g_test_run();
}
