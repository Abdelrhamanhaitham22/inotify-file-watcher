#define _GNU_SOURCE
#include "watch_table.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int wd;
    char *path;   /* owned by the table (allocated with strdup) */
} WatchEntry;

static WatchEntry *g_table = NULL;
static size_t g_count = 0;
static size_t g_capacity = 0;

static int g_fd = -1;          /* inotify fd (set by wt_watch_root)  */
static uint32_t g_mask = 0;    /* mask used for every watch          */
static int g_root_wd = -1;     /* wd of the root directory           */

void wt_init(void) {
    wt_free();
}

void wt_free(void) {
    for (size_t i = 0; i < g_count; i++) {
        free(g_table[i].path);
    }
    free(g_table);
    g_table = NULL;
    g_count = 0;
    g_capacity = 0;
    g_fd = -1;
    g_mask = 0;
    g_root_wd = -1;
}

int wt_add(int wd, const char *path) {
    if (wd < 0 || path == NULL) {
        return -1;
    }

    /* Same wd again: just replace the stored path. */
    for (size_t i = 0; i < g_count; i++) {
        if (g_table[i].wd == wd) {
            char *copy = strdup(path);
            if (!copy) return -1;
            free(g_table[i].path);
            g_table[i].path = copy;
            return 0;
        }
    }

    /* Grow the array when it is full. */
    if (g_count == g_capacity) {
        size_t new_cap = (g_capacity == 0) ? 16 : g_capacity * 2;
        WatchEntry *bigger = realloc(g_table, new_cap * sizeof(*bigger));
        if (!bigger) return -1;
        g_table = bigger;
        g_capacity = new_cap;
    }

    char *copy = strdup(path);
    if (!copy) return -1;

    g_table[g_count].wd = wd;
    g_table[g_count].path = copy;
    g_count++;
    return 0;
}

const char *wt_find(int wd) {
    for (size_t i = 0; i < g_count; i++) {
        if (g_table[i].wd == wd) {
            return g_table[i].path;
        }
    }
    return NULL;
}

int wt_find_by_path(const char *path) {
    if (path == NULL) return -1;
    for (size_t i = 0; i < g_count; i++) {
        if (strcmp(g_table[i].path, path) == 0) {
            return g_table[i].wd;
        }
    }
    return -1;
}

int wt_remove(int wd) {
    for (size_t i = 0; i < g_count; i++) {
        if (g_table[i].wd == wd) {
            free(g_table[i].path);
            g_table[i] = g_table[g_count - 1];  /* fill the hole with the last entry */
            g_count--;
            return 0;
        }
    }
    return -1;
}

size_t wt_count(void) {
    return g_count;
}

int wt_add_recursive(int fd, const char *dir, uint32_t mask) {
    int wd = inotify_add_watch(fd, dir, mask);
    if (wd < 0) {
        fprintf(stderr, "wt: cannot watch '%s': %s%s\n", dir, strerror(errno),
                (errno == ENOSPC)
                    ? " (watch limit reached, see /proc/sys/fs/inotify/max_user_watches)"
                    : "");
        return -1;
    }

    if (wt_add(wd, dir) < 0) {
        fprintf(stderr, "wt: out of memory while storing '%s'\n", dir);
        inotify_rm_watch(fd, wd);
        return -1;
    }

    int total = 1;

    DIR *d = opendir(dir);
    if (!d) {
        fprintf(stderr, "wt: cannot open '%s': %s\n", dir, strerror(errno));
        return total;   /* the directory itself is watched, just not its children */
    }

    size_t dir_len = strlen(dir);
    const char *sep = (dir_len > 0 && dir[dir_len - 1] == '/') ? "" : "/";

    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        char child[PATH_MAX];
        int n = snprintf(child, sizeof(child), "%s%s%s", dir, sep, entry->d_name);
        if (n < 0 || (size_t)n >= sizeof(child)) {
            fprintf(stderr, "wt: path too long under '%s', skipped\n", dir);
            continue;
        }

        /* lstat (not stat) so symbolic links are not followed. */
        struct stat st;
        if (lstat(child, &st) < 0 || !S_ISDIR(st.st_mode)) {
            continue;
        }

        int added = wt_add_recursive(fd, child, mask);
        if (added > 0) {
            total += added;
        }
    }

    closedir(d);
    return total;
}

int wt_watch_root(int fd, const char *root, uint32_t mask) {
    g_fd = fd;
    g_mask = mask;
    int added = wt_add_recursive(fd, root, mask);
    if (added > 0) {
        g_root_wd = wt_find_by_path(root);
    }
    return added;
}

int wt_root_wd(void) {
    return g_root_wd;
}

int wt_handle_event(const struct inotify_event *ev) {
    if (ev == NULL || (ev->mask & IN_Q_OVERFLOW)) {
        return WT_EVENT_NONE;               /* overflow has wd = -1 */
    }

    /* The kernel dropped this watch (directory deleted, or we removed it). */
    if (ev->mask & IN_IGNORED) {
        int was_root = (ev->wd == g_root_wd);
        wt_remove(ev->wd);
        if (was_root) {
            g_root_wd = -1;
            return WT_ROOT_GONE;
        }
        return WT_EVENT_NONE;               /* a sub-directory vanished: normal */
    }

    /* Only reported if IN_DELETE_SELF / IN_MOVE_SELF are in the watch mask. */
    if (ev->mask & (IN_DELETE_SELF | IN_MOVE_SELF)) {
        return (ev->wd == g_root_wd) ? WT_ROOT_GONE : WT_EVENT_NONE;
    }

    /* A new directory appeared: watch it too (and scan what is already in it). */
    if ((ev->mask & IN_ISDIR) && (ev->mask & (IN_CREATE | IN_MOVED_TO)) &&
        ev->len > 0 && g_fd >= 0) {
        const char *base = wt_find(ev->wd);
        if (base != NULL) {
            char path[PATH_MAX];
            size_t bl = strlen(base);
            const char *sep = (bl > 0 && base[bl - 1] == '/') ? "" : "/";
            int n = snprintf(path, sizeof(path), "%s%s%s", base, sep, ev->name);
            if (n > 0 && (size_t)n < sizeof(path)) {
                wt_add_recursive(g_fd, path, g_mask);
            }
        }
    }
    return WT_EVENT_NONE;
}
