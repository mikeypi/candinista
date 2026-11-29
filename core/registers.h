#ifndef REGISTERS_H
#define REGISTERS_H

#include <glib/gstdio.h>
#include <stdbool.h>

#define RZERO 0
#define RLAST 128

typedef struct {
    double value;
    gint64 last_update;
    bool valid;
} data_register;

extern data_register data_register_file[RLAST - RZERO];

extern void register_write (unsigned int id, double value);
extern bool register_read (unsigned int id, double *result);
extern void registers_invalidate_all (void);

#endif



