#ifndef EVENTS_H
#define EVENTS_H

#include <limits.h>
#include <stddef.h>
#include <stdio.h>

typedef enum { EV_CREATED, EV_MODIFIED, EV_DELETED } event_type_t;

typedef struct {
    event_type_t type;
    char filename[NAME_MAX + 1];
    char path[PATH_MAX];
    char timestamp[32];              /* ISO 8601 */
} file_event_t;

/* Called once per file event (print it, log it, ...) */
typedef void (*event_handler_t)(const file_event_t *ev, void *ctx);

#define EVENTS_OK          0
#define EVENTS_ERROR      -1
#define EVENTS_DIR_GONE    1         /* watched directory removed or moved */

int events_read(int fd, const char *dir, event_handler_t handler, void *ctx);
int events_process_buffer(const char *buf, size_t len, const char *dir,
                          event_handler_t handler, void *ctx);
const char *events_type_name(event_type_t type);
void events_write_json(FILE *out, const file_event_t *ev);

#endif
