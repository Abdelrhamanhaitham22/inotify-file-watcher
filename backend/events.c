#include "events.h"

#include <errno.h>
#include <string.h>
#include <sys/inotify.h>
#include <time.h>
#include <unistd.h>

const char *events_type_name(event_type_t type)
{
    switch (type) {
    case EV_CREATED:  return "CREATED";
    case EV_MODIFIED: return "MODIFIED";
    case EV_DELETED:  return "DELETED";
    }
    return "UNKNOWN";
}

/* 2026-12-03T22:14:00+02:00 */
static void make_timestamp(char *out, size_t size)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    size_t n = strftime(out, size, "%Y-%m-%dT%H:%M:%S%z", &tm);
    if (n >= 5 && n + 1 < size) {    /* +0200 -> +02:00 */
        memmove(out + n - 1, out + n - 2, 3);
        out[n - 2] = ':';
    }
}

int events_process_buffer(const char *buf, size_t len, const char *dir,
                          event_handler_t handler, void *ctx)
{
    size_t offset = 0;
    int result = EVENTS_OK;

    while (offset + sizeof(struct inotify_event) <= len) {
        const struct inotify_event *raw =
            (const struct inotify_event *)(buf + offset);
        size_t record = sizeof(struct inotify_event) + raw->len;
        if (offset + record > len)
            return EVENTS_ERROR;     /* truncated record */
        offset += record;

        if (raw->mask & IN_Q_OVERFLOW) {
            printf("{\"type\":\"error\",\"code\":\"QUEUE_OVERFLOW\","
                   "\"message\":\"Some events were lost\"}\n");
            fflush(stdout);
            continue;
        }
        if (raw->mask & (IN_DELETE_SELF | IN_MOVE_SELF | IN_IGNORED)) {
            result = EVENTS_DIR_GONE;
            continue;
        }
        if (raw->len == 0 || (raw->mask & IN_ISDIR))
            continue;                /* files only */

        file_event_t ev;
        if (raw->mask & IN_CREATE)      ev.type = EV_CREATED;
        else if (raw->mask & IN_MODIFY) ev.type = EV_MODIFIED;
        else if (raw->mask & IN_DELETE) ev.type = EV_DELETED;
        else continue;

        snprintf(ev.filename, sizeof ev.filename, "%s", raw->name);
        int n = snprintf(ev.path, sizeof ev.path, "%s/%s", dir, raw->name);
        if (n < 0 || (size_t)n >= sizeof ev.path)
            continue;                /* path too long */
        make_timestamp(ev.timestamp, sizeof ev.timestamp);
        handler(&ev, ctx);
    }
    return result;
}

int events_read(int fd, const char *dir, event_handler_t handler, void *ctx)
{
    char buf[4096]
        __attribute__((aligned(__alignof__(struct inotify_event))));

    ssize_t len = read(fd, buf, sizeof buf);
    if (len < 0)    /* a signal or no data is not a failure */
        return (errno == EINTR || errno == EAGAIN) ? EVENTS_OK : EVENTS_ERROR;
    if (len == 0)
        return EVENTS_ERROR;
    return events_process_buffer(buf, (size_t)len, dir, handler, ctx);
}

static void write_string(FILE *out, const char *s)
{
    fputc('"', out);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') fprintf(out, "\\%c", c);
        else if (c < 0x20)         fprintf(out, "\\u%04x", c);
        else                       fputc(c, out);
    }
    fputc('"', out);
}

void events_write_json(FILE *out, const file_event_t *ev)
{
    fprintf(out, "{\"type\":\"event\",\"event\":\"%s\",\"filename\":",
            events_type_name(ev->type));
    write_string(out, ev->filename);
    fputs(",\"path\":", out);
    write_string(out, ev->path);
    fputs(",\"timestamp\":", out);
    write_string(out, ev->timestamp);
    fputs("}\n", out);
    fflush(out);
}
