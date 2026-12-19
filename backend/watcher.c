/* Adapted from the team's original inotify engine to the final watcher.h API. */
#include "watcher.h"
#include "cli.h"
#include <sys/inotify.h>
#include <poll.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <stdio.h>
static int fd = -1, wd = -1;
static char directory[PATH_MAX];
int watcher_init(const char *dir, int recursive) {
    if (recursive) { fprintf(stderr,"Recursive mode is not enabled in this release\n"); return EXIT_BAD_ARGS; }
    fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd < 0) return EXIT_INOTIFY_INIT;
    wd = inotify_add_watch(fd, dir, IN_CREATE | IN_MODIFY | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF | IN_ONLYDIR);
    if (wd < 0) return errno == EACCES ? EXIT_PERMISSION : EXIT_WATCH_ADD;
    snprintf(directory, sizeof directory, "%s", dir);
    return 0;
}
int watcher_run(volatile sig_atomic_t *stop, event_handler_t handler, void *ctx) {
    struct pollfd p = { .fd = fd, .events = POLLIN };
    while (!*stop) {
        int rc = poll(&p, 1, 200);
        if (rc < 0) { if (errno == EINTR) continue; return EXIT_GENERAL; }
        if (!rc) continue;
        if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) return EXIT_GENERAL;
        if (p.revents & POLLIN) {
            rc = events_read(fd, directory, handler, ctx);
            if (rc == EVENTS_DIR_GONE) return WATCHER_DIR_GONE;
            if (rc != EVENTS_OK) return EXIT_GENERAL;
        }
    }
    return 0;
}
void watcher_cleanup(void) {
    if (fd >= 0) { if (wd >= 0) inotify_rm_watch(fd, wd); close(fd); }
    fd = wd = -1;
}
