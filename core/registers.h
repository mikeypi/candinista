#ifndef REGISTERS_H
#define REGISTERS_H

#include <glib/gstdio.h>
#include <stdbool.h>

#define RZERO 0
#define RLAST 128

typedef enum { VALID, STALE, TIMEOUT } register_state;

typedef struct {
  double value;
  gint64 last_update;
  bool valid;
  gint64 timeout;
  guint64 revision;
} data_register;

extern data_register data_register_file[RLAST - RZERO];

/* A group is published atomically with one reception timestamp. */
extern void register_write_group(const unsigned int *ids, unsigned int count,
                                 const double *values);
/* Only the first register determines validity and timeout.
 * All group members must be updated together and never independently
 * invalidated. VALID and TIMEOUT supply values; STALE leaves them unchanged. */
extern register_state register_read_group(const unsigned int *ids,
                                          unsigned int count, double *values);
/* Revision and state are sampled under the same lock as values. */
extern register_state register_read_group_revision(const unsigned int *ids,
    unsigned int count, double *values, guint64 *revision);
extern void register_write(unsigned int id, double value);
/* VALID and TIMEOUT supply a value; STALE leaves result unchanged. */
extern register_state register_read(unsigned int id, double *result);
extern gint64 register_get_timeout(unsigned int id);
extern void register_set_timeout(unsigned int id, gint64 timeout);

#endif
