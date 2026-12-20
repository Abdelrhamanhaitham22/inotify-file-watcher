/* output.h - JSON Lines output (stdout protocol) - Section 10 of the PRD */
#ifndef OUTPUT_H
#define OUTPUT_H

#include <stdio.h>

/* Write s as an escaped, quoted JSON string to f. */
void json_write_string(FILE *f, const char *s);

/* Write one event object + '\n' to f (same format for stdout and log file).
 * Returns 0 on success, -1 on write error. */
int json_write_event(FILE *f, const char *event, const char *filename,
                     const char *path, const char *timestamp);

/* Protocol messages on stdout. Each one is flushed immediately. */
int out_event(const char *event, const char *filename, const char *path,
              const char *timestamp);
int out_status(const char *status);                      /* ACTIVE / STOPPED */
int out_error(const char *code, const char *message);

#endif
