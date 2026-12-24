#ifndef LOGGING_POLICY_H
#define LOGGING_POLICY_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint32_t can_id;
  unsigned int interval_ms;
  bool disabled;
} LoggingFrame;

/* The caller supplies the normalized numeric CAN ID. A negative result
 * excludes the frame; zero logs every frame; a positive result throttles
 * each stream by that many microseconds. Full capture (-D) deliberately
 * bypasses the configured policy, including disabled IDs. */
static inline int64_t logging_policy_interval_us(
    uint32_t id, bool full_capture, bool default_disabled,
    unsigned int default_interval_ms, const LoggingFrame *frames,
    unsigned int count) {
  if (full_capture)
    return 0;
  for (unsigned int i = 0; i < count; ++i)
    if (frames[i].can_id == id)
      return frames[i].disabled ? -1 : (int64_t)frames[i].interval_ms * 1000;
  return default_disabled ? -1 : (int64_t)default_interval_ms * 1000;
}

#endif
