/* logger.c - persistent event logging */
#define _GNU_SOURCE
#include "logger.h"
#include "output.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static FILE *g_log = NULL;

static int mkdir_p(const char *dir)
{
    char tmp[PATH_MAX];
    size_t len = strlen(dir);
    if (len == 0 || len >= sizeof tmp) { errno = ENAMETOOLONG; return -1; }
    memcpy(tmp, dir, len + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

/* Directory part of path, "." if none. */
static void parent_dir(const char *path, char *out, size_t size)
{
    const char *slash = strrchr(path, '/');
    if (!slash)            snprintf(out, size, ".");
    else if (slash == path) snprintf(out, size, "/");
    else                   snprintf(out, size, "%.*s", (int)(slash - path), path);
}

int logger_init(const char *path)
{
    char dir[PATH_MAX];
    if (g_log) return 0;
    parent_dir(path, dir, sizeof dir);
    if (mkdir_p(dir) != 0) return -1;
    g_log = fopen(path, "a");              /* append: never overwrite */
    return g_log ? 0 : -1;
}

int logger_write_event(const char *event, const char *filename,
                       const char *path, const char *timestamp)
{
    if (!g_log) { errno = EBADF; return -1; }
    if (json_write_event(g_log, event, filename, path, timestamp) != 0) return -1;
    return fflush(g_log) == 0 ? 0 : -1;
}

void logger_close(void)
{
    if (g_log) { fflush(g_log); fclose(g_log); g_log = NULL; }
}

void logger_timestamp(char *buf, size_t size)
{
    time_t now = time(NULL);
    struct tm tm;
    char z[8];
    localtime_r(&now, &tm);
    strftime(buf, size, "%Y-%m-%dT%H:%M:%S", &tm);
    strftime(z, sizeof z, "%z", &tm);               /* +0200 -> +02:00 */
    size_t n = strlen(buf);
    if (strlen(z) == 5 && n + 7 <= size)
        snprintf(buf + n, size - n, "%.3s:%.2s", z, z + 3);
}

int logger_path_inside_dir(const char *log_path, const char *watched_dir)
{
    char dir[PATH_MAX], rdir[PATH_MAX], rwatch[PATH_MAX], full[PATH_MAX + 1];
    const char *slash = strrchr(log_path, '/');
    const char *base = slash ? slash + 1 : log_path;

    parent_dir(log_path, dir, sizeof dir);
    if (mkdir_p(dir) != 0) return -1;
    if (!realpath(dir, rdir) || !realpath(watched_dir, rwatch)) return -1;
    snprintf(full, sizeof full, "%s/%s", strcmp(rdir, "/") ? rdir : "", base);

    char existing[PATH_MAX];
    if (realpath(log_path, existing)) snprintf(full, sizeof full, "%s", existing);
    size_t wl = strlen(rwatch);
    if (strcmp(rwatch, "/") == 0) return 1;
    return (strncmp(full, rwatch, wl) == 0 && (full[wl] == '/' || full[wl] == '\0')) ? 1 : 0;
}
