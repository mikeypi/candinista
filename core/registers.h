#ifndef REGISTERS_H
#define REGISTERS_H

#include <glib/gstdio.h>
#include <stdbool.h>

#define RZERO 0
#define RLAST 128

typedef enum {VALID, STALE, TIMEOUT} register_state;

typedef struct {
    double value;
    gint64 last_update;
    bool valid;
    gint64 timeout;
} data_register;

extern data_register data_register_file[RLAST - RZERO];

extern void register_write (unsigned int id, double value);
extern register_state register_read (unsigned int id, double *result);
extern gint64 register_get_timeout(unsigned int id);
extern void register_set_timeout (unsigned int id, gint64 timeout);

#endif



