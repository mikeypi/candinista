#include "registers.h"

static GMutex register_mutex;

data_register data_register_file[RLAST - RZERO];

void register_write (unsigned int id, double value) {

    if (id >= RLAST) {
        return;
    }
    
    g_mutex_lock(&register_mutex);

    data_register_file[id].value = value;
    data_register_file[id].valid = true;
    data_register_file[id].last_update = g_get_monotonic_time();

    g_mutex_unlock(&register_mutex);
}

extern register_state register_read (unsigned int id, double *result) {

    g_mutex_lock(&register_mutex);

    if (data_register_file[id].timeout > 0) {
        if ((g_get_monotonic_time() - data_register_file[id].last_update) > data_register_file[id].timeout) {
            g_mutex_unlock(&register_mutex);
            return (TIMEOUT);
        }
    }

    if (data_register_file[id].valid) {
        *result = data_register_file[id].value;
        g_mutex_unlock(&register_mutex);
        return (VALID);
    }

    g_mutex_unlock(&register_mutex);
    return (STALE);
}

void register_set_timeout (unsigned int id, gint64 timeout) {

    g_mutex_lock(&register_mutex);
    data_register_file[id].timeout = timeout;
    g_mutex_unlock(&register_mutex);
}


gint64 register_get_timeout(unsigned int id) {
    if (id >= RLAST) return 0;
    g_mutex_lock(&register_mutex);
    gint64 timeout = data_register_file[id].timeout;
    g_mutex_unlock(&register_mutex);
    return timeout;
}
