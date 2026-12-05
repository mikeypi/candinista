#ifndef CAN_DECODE_H
#define CAN_DECODE_H

#include <stdbool.h>
#include <linux/can.h>
#include "configuration.h"

bool can_process_frame(const Configuration *cfg, const struct can_frame *frame);

#endif
