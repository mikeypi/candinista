#ifndef REGISTERS_H
#define REGISTERS_H

#include <glib/gstdio.h>
#include <stdbool.h>

#define RZERO 0
#define RLAST 128

typedef enum { VALID, STALE, TIMEOUT, INVALID } register_state;

/* A group is published atomically with one reception timestamp. */
extern void register_write_group(const unsigned int *ids, unsigned int count,
                                 const double *values);
/* NaN denotes a received invalid sample. Group reads report INVALID if
 * any member is invalid; individual reads remain independent. The first
 * member determines reception timeout. INVALID and STALE leave values unchanged; TIMEOUT may supply NaN. */
extern register_state register_read_group(const unsigned int *ids,
                                          unsigned int count, double *values);
/* Revision and state are sampled under the same lock as values. */
extern register_state register_read_group_revision(const unsigned int *ids,
    unsigned int count, double *values, guint64 *revision);
/* Atomic snapshot: INVALID also supplies values, with NaN for invalid members. */
extern register_state register_read_group_partial(const unsigned int *ids,
    unsigned int count, double *values, guint64 *revision);
extern void register_write(unsigned int id, double value);
/* VALID and TIMEOUT supply a value (possibly NaN on timeout); INVALID and STALE leave it unchanged. */
extern register_state register_read(unsigned int id, double *result);
extern gint64 register_get_timeout(unsigned int id);
extern void register_set_timeout(unsigned int id, gint64 timeout);

#endif
