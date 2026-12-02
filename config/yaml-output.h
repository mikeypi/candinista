#ifndef YAML_OUTPUT_H
#define YAML_OUTPUT_H
#include <stdio.h>

/* YAML double-quoted scalar; preserve UTF-8 and escape control bytes. */
static inline void yaml_print_string(FILE *fp, const char *key,
                                     const char *value) {
  fprintf(fp, "%s: \"", key);
  for (const unsigned char *p = (const unsigned char *)(value ? value : ""); *p;
       ++p) {
    if (*p == '\\' || *p == '"')
      fprintf(fp, "\\%c", *p);
    else if (*p < 32 || *p == 127)
      fprintf(fp, "\\x%02x", (unsigned)*p);
    else
      fputc(*p, fp);
  }
  fputs("\"\n", fp);
}
#endif
