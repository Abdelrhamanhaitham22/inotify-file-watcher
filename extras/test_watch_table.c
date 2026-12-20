#define _GNU_SOURCE
#include "watch_table.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;

#define CHECK(cond, msg)                                         \
    do {                                                         \
        if (cond) {                                              \
            printf("  PASS: %s\n", msg);                         \
        } else {                                                 \
            printf("  FAIL: %s  (line %d)\n", msg, __LINE__);    \
            failures++;                                          \
        }                                                        \
    } while (0)

static void test_basic(void) {
    printf("Test 1: add / find / replace / remove\n");
    wt_init();
    CHECK(wt_count() == 0, "table starts empty");
    CHECK(wt_find(5) == NULL, "unknown wd returns NULL");

    CHECK(wt_add(1, "/tmp/a") == 0, "add wd 1");
    CHECK(wt_add(2, "/tmp/a/b") == 0, "add wd 2");
    CHECK(wt_count() == 2, "count is 2");
    CHECK(strcmp(wt_find(1), "/tmp/a") == 0, "find wd 1");
    CHECK(strcmp(wt_find(2), "/tmp/a/b") == 0, "find wd 2");
    CHECK(wt_find_by_path("/tmp/a/b") == 2, "find wd by path");
    CHECK(wt_find_by_path("/nope") == -1, "unknown path gives -1");

    CHECK(wt_add(1, "/tmp/renamed") == 0, "same wd replaces path");
    CHECK(wt_count() == 2, "count unchanged after replace");
    CHECK(strcmp(wt_find(1), "/tmp/renamed") == 0, "path was replaced");

    CHECK(wt_add(-1, "/x") == -1, "negative wd rejected");
    CHECK(wt_add(3, NULL) == -1, "NULL path rejected");

    CHECK(wt_remove(1) == 0, "remove wd 1");
    CHECK(wt_find(1) == NULL, "wd 1 is gone");
    CHECK(strcmp(wt_find(2), "/tmp/a/b") == 0, "wd 2 still correct");
    CHECK(wt_remove(1) == -1, "removing twice fails cleanly");
    wt_free();
}

static void test_growth(void) {
    printf("Test 2: table grows past its first size\n");
    wt_init();
    int ok = 1;
    for (int i = 0; i < 500; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/dir/%d", i);
        if (wt_add(i + 1, p) != 0) ok = 0;
    }
    CHECK(ok, "500 adds succeeded");
    CHECK(wt_count() == 500, "count is 500");
    CHECK(strcmp(wt_find(250), "/dir/249") == 0, "entry in the middle is correct");
    wt_free();
    CHECK(wt_count() == 0, "wt_free empties the table");
}

static void make(const char *base, const char *rel) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s", base, rel);
    mkdir(p, 0755);
}

static void test_recursive(void) {
    printf("Test 3: recursive scan of a real directory tree\n");
    char root[] = "/tmp/wt_test_XXXXXX";
    if (!mkdtemp(root)) {
        perror("mkdtemp");
        failures++;
        return;
    }

    /* root/a/b/c   root/a/d   root/a/f.txt   root/a/b/loop -> root */
    make(root, "a");
    make(root, "a/b");
    make(root, "a/b/c");
    make(root, "a/d");
    char p[512];
    snprintf(p, sizeof(p), "%s/a/f.txt", root);
    FILE *f = fopen(p, "w");
    if (f) fclose(f);
    snprintf(p, sizeof(p), "%s/a/b/loop", root);
    if (symlink(root, p) != 0) perror("symlink");

    int fd = inotify_init1(0);
    if (fd < 0) {
        perror("inotify_init1");
        failures++;
        return;
    }

    wt_init();
    int added = wt_add_recursive(fd, root, IN_CREATE | IN_DELETE | IN_MODIFY);
    CHECK(added == 5, "5 directories watched (root, a, a/b, a/b/c, a/d)");
    CHECK(wt_count() == 5, "table holds 5 entries");

    const char *rels[] = {"", "/a", "/a/b", "/a/b/c", "/a/d"};
    for (int i = 0; i < 5; i++) {
        snprintf(p, sizeof(p), "%s%s", root, rels[i]);
        int wd = wt_find_by_path(p);
        char msg[600];
        snprintf(msg, sizeof(msg), "wd found for %s", p);
        CHECK(wd >= 0 && strcmp(wt_find(wd), p) == 0, msg);
    }

    snprintf(p, sizeof(p), "%s/a/f.txt", root);
    CHECK(wt_find_by_path(p) == -1, "plain files are not watched");
    snprintf(p, sizeof(p), "%s/a/b/loop", root);
    CHECK(wt_find_by_path(p) == -1, "symlink is not followed (no infinite loop)");

    CHECK(wt_add_recursive(fd, "/this/does/not/exist", IN_CREATE) == -1,
          "missing directory returns -1");

    wt_free();
    close(fd);

    char cmd[600];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    if (system(cmd) != 0) fprintf(stderr, "cleanup failed for %s\n", root);
}

static struct inotify_event *fake(int wd, uint32_t mask, const char *name) {
    size_t nl = name ? strlen(name) + 1 : 0;
    struct inotify_event *e = calloc(1, sizeof(*e) + nl);
    e->wd = wd; e->mask = mask; e->len = (uint32_t)nl;
    if (name) memcpy(e->name, name, nl);
    return e;
}

static void test_handle_event(void) {
    printf("Test 4: wt_handle_event (new dirs, deleted dirs, root removed)\n");
    char root[] = "/tmp/wt_test_XXXXXX";
    if (!mkdtemp(root)) { perror("mkdtemp"); failures++; return; }
    int fd = inotify_init1(0);
    wt_init();
    uint32_t mask = IN_CREATE | IN_DELETE | IN_MODIFY | IN_DELETE_SELF | IN_MOVE_SELF;
    CHECK(wt_watch_root(fd, root, mask) == 1, "root watched");
    int root_wd = wt_root_wd();
    CHECK(root_wd >= 0 && strcmp(wt_find(root_wd), root) == 0, "root wd remembered");

    /* a new directory (with a sub-directory already inside) appears */
    char p[512];
    snprintf(p, sizeof(p), "%s/fresh", root);            mkdir(p, 0755);
    snprintf(p, sizeof(p), "%s/fresh/inner", root);      mkdir(p, 0755);
    struct inotify_event *e = fake(root_wd, IN_CREATE | IN_ISDIR, "fresh");
    CHECK(wt_handle_event(e) == WT_EVENT_NONE, "new dir event is not an error");
    free(e);
    CHECK(wt_count() == 3, "fresh and fresh/inner were added");
    snprintf(p, sizeof(p), "%s/fresh/inner", root);
    int inner_wd = wt_find_by_path(p);
    CHECK(inner_wd >= 0, "inner directory is in the table");

    /* a plain FILE creation must not change the table */
    e = fake(root_wd, IN_CREATE, "file.txt");
    wt_handle_event(e); free(e);
    CHECK(wt_count() == 3, "file creation does not add a watch");

    /* a sub-directory is deleted: forget it, but it is NOT 'root gone' */
    e = fake(inner_wd, IN_IGNORED, NULL);
    CHECK(wt_handle_event(e) == WT_EVENT_NONE, "deleted sub-dir is not root-gone");
    free(e);
    CHECK(wt_find(inner_wd) == NULL && wt_count() == 2, "deleted sub-dir removed from table");

    /* the root directory itself goes away */
    e = fake(root_wd, IN_DELETE_SELF, NULL);
    CHECK(wt_handle_event(e) == WT_ROOT_GONE, "IN_DELETE_SELF on root reports root-gone");
    free(e);
    e = fake(root_wd, IN_IGNORED, NULL);
    CHECK(wt_handle_event(e) == WT_ROOT_GONE, "IN_IGNORED on root reports root-gone");
    free(e);
    CHECK(wt_root_wd() == -1, "root wd cleared");

    wt_free();
    close(fd);
    char cmd[600];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    if (system(cmd) != 0) fprintf(stderr, "cleanup failed for %s\n", root);
}

int main(void) {
    test_basic();
    test_growth();
    test_recursive();
    test_handle_event();

    if (failures == 0) {
        printf("\nALL TESTS PASSED\n");
        return 0;
    }
    printf("\n%d TEST(S) FAILED\n", failures);
    return 1;
}
