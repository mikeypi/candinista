#include <assert.h>
#include <limits.h>
#include "logging-policy.h"

int main(void) {
  LoggingFrame frames[] = {
    { .can_id = 0x123, .interval_ms = 20 },
    { .can_id = 0x456, .interval_ms = 0 },
    { .can_id = 0x789, .interval_ms = 50, .disabled = true },
    { .can_id = 0x1fffffff, .interval_ms = UINT_MAX },
  };
#define INTERVAL(id, full, off, ms) logging_policy_interval_us(id, full, off, ms, frames, 4)
  assert(INTERVAL(0x321, false, false, 100) == 100000);
  assert(INTERVAL(0x321, false, false, 0) == 0);
  assert(INTERVAL(0x321, false, true, 100) == -1);
  assert(INTERVAL(0x123, false, true, 100) == 20000);
  assert(INTERVAL(0x456, false, true, 100) == 0);
  assert(INTERVAL(0x789, false, false, 100) == -1);
  assert(INTERVAL(0x789, true, true, 100) == 0);
  assert(INTERVAL(0x321, true, true, 100) == 0);
  assert(INTERVAL(0x1fffffff, false, false, 100) == (int64_t)UINT_MAX * 1000);
  assert(logging_policy_interval_us(0x123, false, false, 100, 0, 0) == 100000);
#undef INTERVAL
  return 0;
}
