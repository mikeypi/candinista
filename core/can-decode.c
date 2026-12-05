/*
 * Copyright (c) 2024, Joseph Hollinger
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 * contributors may be used to endorse or promote products derived from
 * this software without specific prior written permission.

 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "can-decode.h"
#include "registers.h"

static const Sensor *get_first_sensor_for_can_id(const Configuration *cfg, uint32_t can_id) {
  return g_hash_table_lookup(cfg -> sensor_hash_table, GINT_TO_POINTER(can_id));
}

/* Decode matching sensors and publish their values as one register group. */
bool
can_process_frame (const Configuration *cfg, const struct can_frame *frame)
{
    if (frame -> can_id & (CAN_RTR_FLAG | CAN_ERR_FLAG)) {
        return (FALSE);
    }

    uint32_t can_id;

    if (frame -> can_id & CAN_EFF_FLAG) {
        /* Extended frame */
        can_id = frame -> can_id & CAN_EFF_MASK;
    } else {
        /* Standard frame */
        can_id = frame -> can_id & CAN_SFF_MASK;
    }

    const Sensor *s;

    if (NULL == (s = get_first_sensor_for_can_id (cfg, can_id))) {
        return (FALSE);
    }

    unsigned int ids[RLAST];
    double values[RLAST];
    unsigned int count = 0;

    while ((s < cfg -> sensors + cfg -> sensor_count)) {

        if (s -> can_id != can_id) {
            break;
        }

        if (s -> multiplexed) {
            int m = s -> multiplexer_offset;

            if (m < 0 || m >= frame -> len) {
                return FALSE;
            }

            if (frame -> data[m] != s -> multiplexer_value) {
                s++;
                continue;
            }
        }

        double value;
        if (!sensor_decode(s, frame, &value))
            return FALSE;

        if (s -> data_register_id >= RLAST)
            return FALSE;

        {
            unsigned int i;
            for (i = 0; i < count; i++) {
                if (ids[i] == s -> data_register_id)
                    break;
            }
            if (i == count)
                ids[count++] = s -> data_register_id;
            values[i] = value;
        }

        s++;
    }

    register_write_group(ids, count, values);
    return TRUE;
}
