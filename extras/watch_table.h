#ifndef WATCH_TABLE_H
#define WATCH_TABLE_H

/*
 * watch_table: remembers which directory each inotify watch descriptor (wd)
 * belongs to, and can add watches for a whole directory tree.
 *
 * Why: the kernel gives us only (wd, file name) for each event. To print the
 * full path we need  wd -> directory path  and then  path + "/" + name.
 */

#include <stddef.h>
#include <stdint.h>
#include <sys/inotify.h>

/* Start with an empty table (safe to call more than once). */
void wt_init(void);

/* Free everything. Call once when the program ends. */
void wt_free(void);

/* Store wd -> path. If wd already exists its path is replaced.
 * Returns 0 on success, -1 on error (bad arguments or out of memory). */
int wt_add(int wd, const char *path);

/* Return the directory path for wd, or NULL if unknown.
 * The returned pointer belongs to the table: do not free it. */
const char *wt_find(int wd);

/* Return the wd stored for exactly this path, or -1 if not found. */
int wt_find_by_path(const char *path);

/* Remove wd from the table. Returns 0 if removed, -1 if it was not there. */
int wt_remove(int wd);

/* Number of watches currently stored. */
size_t wt_count(void);

/* Add an inotify watch for `dir` and for every sub-directory below it, and
 * store each one in the table. Symbolic links are NOT followed (avoids
 * infinite loops).
 *
 * Returns the number of watches added (>= 1), or -1 if `dir` itself could
 * not be watched. Failures on sub-directories are reported on stderr and
 * skipped. */
int wt_add_recursive(int fd, const char *dir, uint32_t mask);

/* ---- helpers for the event loop (recursive monitoring) ---------------- */

#define WT_EVENT_NONE  0   /* nothing special happened                         */
#define WT_ROOT_GONE   1   /* the ROOT watched directory was removed or moved  */

/* Like wt_add_recursive(), but also remembers `fd`, `mask` and which wd is the
 * root directory. Call this once at start-up instead of wt_add_recursive(). */
int wt_watch_root(int fd, const char *root, uint32_t mask);

/* wd of the root directory, or -1 if unknown / already gone. */
int wt_root_wd(void);

/* Call this for EVERY raw inotify event, before using it.
 *  - new sub-directory (IN_CREATE|IN_ISDIR or IN_MOVED_TO|IN_ISDIR):
 *        starts watching it (and everything inside it)
 *  - IN_IGNORED: forgets that wd
 *  - returns WT_ROOT_GONE only when the ROOT directory itself disappeared
 *    (a deleted sub-directory is NOT an error). */
int wt_handle_event(const struct inotify_event *ev);

#endif
