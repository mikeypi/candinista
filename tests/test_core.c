#include <glib.h>
#include <math.h>
#include "sensor.h"
#include "registers.h"
#include "candinista.h"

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

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/core/sensor", test_sensor);
    g_test_add_func("/core/interpolation", test_interpolation);
    g_test_add_func("/core/registers", test_registers);
    return g_test_run();
}
