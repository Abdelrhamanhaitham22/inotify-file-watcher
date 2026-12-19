/* watcher.h - CONTRACT between main.c (Member 4) and the engine (Member 1).
 * Built on top of Member 2's events.h (events_read / event_handler_t) and
 * Rawan's watch_table.h (recursive watches). */
#ifndef WATCHER_H
#define WATCHER_H

#include <signal.h>
#include "events.h"

#define WATCHER_DIR_GONE 100   /* watched directory was removed or moved */

/* inotify_init1 + inotify_add_watch (recursive if requested).
 * Returns 0, or an exit code from cli.h (EXIT_INOTIFY_INIT,
 * EXIT_WATCH_ADD, EXIT_PERMISSION). */
int  watcher_init(const char *dir, int recursive);

/* Read loop. Calls handler() for every file event. Returns when *stop is set:
 * 0 = clean stop, WATCHER_DIR_GONE, or an exit code on fatal error. */
int  watcher_run(volatile sig_atomic_t *stop, event_handler_t handler, void *ctx);

/* inotify_rm_watch + close(fd) + free the watch table. Safe after failed init. */
void watcher_cleanup(void);

#endif
