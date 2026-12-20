/* logger.h - persistent event log (append-only, JSON Lines) */
#ifndef LOGGER_H
#define LOGGER_H

#include <stddef.h>

#define LOGGER_DEFAULT_PATH "logs/events.log"

/* Create parent directories if needed and open the log in append mode.
 * Returns 0 on success, -1 on failure (errno set). */
int  logger_init(const char *path);

/* Append one event record. Returns 0 on success, -1 on write error. */
int  logger_write_event(const char *event, const char *filename,
                        const char *path, const char *timestamp);

/* Flush and close. Safe to call more than once. */
void logger_close(void);

/* ISO 8601 local time with offset, e.g. 2026-11-25T10:30:01+02:00 */
void logger_timestamp(char *buf, size_t size);

/* Returns 1 if log_path would be inside watched_dir (feedback-loop risk),
 * 0 if not, -1 on error. */
int  logger_path_inside_dir(const char *log_path, const char *watched_dir);

#endif
