#include "registers.h"

#define SENSOR_REGISTER_COUNT 128

data_register data_register_file[RLAST - RZERO];

void register_write (unsigned int id, double value) {
    data_register_file[id].value = value;
    data_register_file[id].valid = true;
    data_register_file[id].last_update = g_get_monotonic_time();
}

extern bool register_read (unsigned int id, double *result) {
    if (data_register_file[id].valid) {
        *result = data_register_file[id].value;
        return (true);
    }

    return (false);
}
