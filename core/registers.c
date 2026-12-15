#include "registers.h"
#include <math.h>

static guint64 next_revision;

static GMutex register_mutex;

typedef struct {
  double value;
  gint64 last_update;
  bool valid;
  gint64 timeout;
  guint64 revision;
} data_register;

static data_register data_register_file[RLAST - RZERO];

void register_write_group(const unsigned int *ids, unsigned int count,
                          const double *values) {
  if (!count)
    return;
  for (unsigned int i = 0; i < count; i++) {
    if (ids[i] >= RLAST)
      return;
  }

  g_mutex_lock(&register_mutex);
  gint64 now = g_get_monotonic_time();
  guint64 revision = data_register_file[ids[0]].revision;
  for (unsigned int i = 0; i < count; i++) {
    const data_register *r = &data_register_file[ids[i]];
    if (!r -> valid || r -> revision != revision ||
        (r -> value != values[i] && !(isnan(r -> value) && isnan(values[i])))) {
      revision = ++next_revision;
      break;
    }
  }
  for (unsigned int i = 0; i < count; i++) {
    data_register *r = &data_register_file[ids[i]];
    r -> revision = revision;
    r -> value = values[i];
    r -> valid = true;
    r -> last_update = now;
  }
  g_mutex_unlock(&register_mutex);
}

void register_write(unsigned int id, double value) {
  register_write_group(&id, 1, &value);
}

static register_state read_group_revision(bool partial, const unsigned int *ids, unsigned int count,
                                   double *values, guint64 *revision) {
  if (revision)
    *revision = 0;
  if (!count)
    return STALE;

  g_mutex_lock(&register_mutex);
  register_state state = STALE;
  for (unsigned int i = 0; i < count; i++) {
    if (ids[i] >= RLAST)
      goto done;
  }

  const data_register *first = &data_register_file[ids[0]];
  if (!first -> valid)
    goto done;

  if (revision)
    *revision = first -> revision;
  state = VALID;
  if (first -> timeout > 0 &&
      g_get_monotonic_time() - first -> last_update > first -> timeout)
    state = TIMEOUT;

  for (unsigned int i = 0; i < count; i++) {
    if (isnan(data_register_file[ids[i]].value)) {
      if (state != TIMEOUT) {
        state = INVALID;
        if (!partial) goto done;
      }
    }
  }
  for (unsigned int i = 0; i < count; i++)
    values[i] = data_register_file[ids[i]].value;

done:
  g_mutex_unlock(&register_mutex);
  return state;
}

register_state register_read_group_revision(const unsigned int *ids, unsigned int count,
    double *values, guint64 *revision) {
  return read_group_revision(false, ids, count, values, revision);
}

register_state register_read_group_partial(const unsigned int *ids, unsigned int count,
    double *values, guint64 *revision) {
  return read_group_revision(true, ids, count, values, revision);
}

register_state register_read_group(const unsigned int *ids, unsigned int count,
                                   double *values) {
  return register_read_group_revision(ids, count, values, NULL);
}

register_state register_read(unsigned int id, double *result) {
  return register_read_group(&id, 1, result);
}

void register_set_timeout(unsigned int id, gint64 timeout) {
  if (id >= RLAST)
    return;
  g_mutex_lock(&register_mutex);
  data_register_file[id].timeout = timeout;
  g_mutex_unlock(&register_mutex);
}

gint64 register_get_timeout(unsigned int id) {
  if (id >= RLAST)
    return 0;
  g_mutex_lock(&register_mutex);
  gint64 timeout = data_register_file[id].timeout;
  g_mutex_unlock(&register_mutex);
  return timeout;
}
