#ifndef CYAML_CONFIG_H
#define CYAML_CONFIG_H
#include "configuration.h"
/* cfg must be empty. On failure, caller destroys any partial configuration.
 * On success, caller also owns the parallel array of timeouts. */
bool cyaml_load_configuration(const char *path, Configuration *cfg, gint64 **timeouts);
bool cyaml_write_configuration(FILE *fp, const Configuration *cfg);
#endif
