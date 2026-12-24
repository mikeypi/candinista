/*
 * Copyright (c) 2024, Joseph Hollinger
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 this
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
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <gtk/gtk.h>
#include <limits.h>
#include <linux/can.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/time.h>
#include <unistd.h>

#include "candinista.h"
#include "configuration.h"


static void sensor_print_config(FILE *fp, Configuration *cfg) {
  for (int i = 0; i < cfg -> sensor_count; i++) {
    sensor_print(fp, &cfg -> sensors[i]);
    fprintf(fp, "\n");
  }
}

int data_logging = 0;
bool logging_full_capture = false;

static FILE *log_file_open(FILE *fp) {
  static int file_number = 0;
  char filepath[PATH_MAX];

  if (NULL != fp) {
    fclose(fp);
    fp = NULL;
  }

  sprintf(filepath, "%s/%s.%d.%d.csv", log_file_directory_name, "Candata",
          getpid(), file_number++);
  return (fopen(filepath, "w"));
}

static void print_full_record(struct can_frame *p1,
                              struct timeval *file_start_time,
                              struct timeval *current_time, FILE *fp) {
  int i;

  fprintf(fp, "%ld:%ld,%X,", current_time -> tv_sec - file_start_time -> tv_sec,
          current_time -> tv_usec, p1 -> can_id);
  for (i = 0; i < CAN_MAX_DLEN; i++) {
    fprintf(fp, "%d", p1 -> data[i]);
    if (i != (CAN_MAX_DLEN - 1)) {
      fprintf(fp, ",");
    }
  }

  fprintf(fp, "\n");
}

static void print_sparse_record(struct can_frame *p1, struct can_frame *p2,
                                struct timeval *file_start_time,
                                struct timeval *current_time, FILE *fp) {
  int i;

  fprintf(fp, "%ld:%ld,,", current_time -> tv_sec - file_start_time -> tv_sec,
          current_time -> tv_usec);
  for (i = 0; i < CAN_MAX_DLEN; i++) {
    if (p1 -> data[i] != p2 -> data[i]) {
      fprintf(fp, "%d", p1 -> data[i]);
    }
    if (i != (CAN_MAX_DLEN - 1)) {
      fprintf(fp, ",");
    }
  }

  fprintf(fp, "\n");
}

/* One timestamp per CAN ID and configured multiplexer byte combination.
 * Only the CAN reader thread accesses this table. Unknown IDs retain their
 * own timers, and standard and extended IDs remain distinct.
 */
static gint64 log_interval_us(const struct can_frame *frame) {
  uint32_t id = frame->can_id &
      ((frame->can_id & CAN_EFF_FLAG) ? CAN_EFF_MASK : CAN_SFF_MASK);
  return logging_policy_interval_us(id, logging_full_capture,
      cfg->logging_default_disabled, cfg->logging_default_interval_ms,
      cfg->logging_frames, cfg->logging_frame_count);
}

static gint64 *log_stream_timestamp(const struct can_frame *frame) {
  static GHashTable *streams = NULL;
  guint8 key[sizeof(frame->can_id) + 1 + CAN_MAX_DLEN] = {0};
  guint8 *present = key + sizeof(frame->can_id);
  guint8 *mux = present + 1;
  uint32_t id = frame->can_id &
      ((frame->can_id & CAN_EFF_FLAG) ? CAN_EFF_MASK : CAN_SFF_MASK);

  memcpy(key, &frame->can_id, sizeof(frame->can_id));
  const Sensor *s = g_hash_table_lookup(cfg->sensor_hash_table,
                                        GUINT_TO_POINTER(id));
  for (; s && s < cfg->sensors + cfg->sensor_count && s->can_id == id; s++) {
    unsigned int m = s->multiplexer_offset;
    if (s->multiplexed && m < CAN_MAX_DLEN && m < frame->len) {
      *present |= (guint8)(1u << m);
      mux[m] = frame->data[m];
    }
  }

  if (!streams)
    streams = g_hash_table_new_full(g_bytes_hash, g_bytes_equal,
                                    (GDestroyNotify)g_bytes_unref, g_free);

  GBytes *lookup = g_bytes_new_static(key, sizeof(key));
  gint64 *last = g_hash_table_lookup(streams, lookup);
  g_bytes_unref(lookup);
  if (!last) {
    last = g_new(gint64, 1);
    *last = -1;
    g_hash_table_insert(streams, g_bytes_new(key, sizeof(key)), last);
  }
  return last;
}

void log_data(struct can_frame *p1) {
  static struct timeval file_start_time;
  static unsigned int call_count = 0;
  static struct can_frame p2;
  static FILE *fp = NULL;
  static gboolean header_written = FALSE;
  struct timeval current_time;
  gboolean new_file = FALSE;

  /* Skip disabled IDs before touching the rotation counter or stream timers.
   * Full capture (-D) bypasses the configured enable/interval policy. */
  gint64 interval = log_interval_us(p1);
  if (interval < 0)
    return;

  /* Preserve call-based rotation for enabled streams, but defer it until
   * an eligible frame. Rotation must not bypass the per-stream throttle.
   */
  if (fp && call_count < 100000)
    call_count++;

  gint64 now = g_get_monotonic_time();
  gint64 *last = interval ? log_stream_timestamp(p1) : NULL;
  if (last && *last >= 0 && now - *last < interval)
    return;

  if (!fp || call_count >= 100000) {
    fp = log_file_open(fp);
    if (!fp) {
      fprintf(stderr, "open for log file %s failed in %s at %d\n",
              log_file_directory_name, __FILE__, __LINE__);
      return;
    }

    if (!header_written) {
      sensor_print_config(fp, cfg);
      header_written = TRUE;
    }
    gettimeofday(&file_start_time, NULL);
    fprintf(fp, "File Start at: %ld:%ld\n\n", file_start_time.tv_sec,
            file_start_time.tv_usec);
    current_time = file_start_time;
    call_count = 0;
    new_file = TRUE;
  } else {
    gettimeofday(&current_time, NULL);
  }

  /* Sparse records still refer to the preceding logged frame, not the
   * preceding received frame. Every rotated file starts with a full record.
   */
  if (new_file || p1->can_id != p2.can_id)
    print_full_record(p1, &file_start_time, &current_time, fp);
  else
    print_sparse_record(p1, &p2, &file_start_time, &current_time, fp);

  p2.can_id = p1->can_id;
  memcpy(p2.data, p1->data, sizeof(p1->data));
  if (last) *last = now;
}
