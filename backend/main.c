/* main.c - backend entry point:
 *   ./watcher [-r] [--log FILE | --no-log] <directory>            */
#define _GNU_SOURCE
#include "cli.h"
#include "events.h"
#include "logger.h"
#include "output.h"
#include "watcher.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>

static volatile sig_atomic_t g_stop = 0;

static int g_log_ok = 0;

static void on_signal(int sig) { (void)sig; g_stop = 1; }

static void install_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;                 /* no SA_RESTART */
    sigaction(SIGINT,  &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);        /* GUI closed the pipe: don't get killed */
}

/* Called by events.c once per file event. */
static void on_event(const file_event_t *ev, void *user)
{
    (void)user;
    const char *name = events_type_name(ev->type);

    if (out_event(name, ev->filename, ev->path, ev->timestamp) != 0)
        g_stop = 1;                          /* stdout gone: stop cleanly */

    if (g_log_ok &&
        logger_write_event(name, ev->filename, ev->path, ev->timestamp) != 0) {
        g_log_ok = 0;                        /* report once, keep monitoring */
        out_error("LOG_WRITE_FAILED", "Cannot write to log file; logging disabled");
    }
}

int main(int argc, char **argv)
{
    cli_options_t opt;
    int rc = cli_parse(argc, argv, &opt);
    if (rc != CLI_PROCEED) return rc;

    install_signals();

    if (opt.log_enabled) {
        if (logger_init(opt.log_path) == 0) g_log_ok = 1;
        else out_error("LOG_INIT_FAILED",
                       "Cannot open log file; continuing without logging");
    }

    rc = watcher_init(opt.dir, opt.recursive);
    if (rc != 0) {
        out_error(rc == EXIT_WATCH_ADD  ? "WATCH_FAILED" :
                  rc == EXIT_PERMISSION ? "PERMISSION_DENIED" :
                                          "INOTIFY_INIT_FAILED",
                  "Failed to start monitoring");
        watcher_cleanup();
        logger_close();
        return rc;
    }

    if (out_status("ACTIVE") != 0) g_stop = 1;                    /* only after successful init */
    rc = watcher_run(&g_stop, on_event, NULL);

    if (rc == WATCHER_DIR_GONE) {
        out_error("DIR_REMOVED", "Monitored directory was removed or moved");
        rc = EXIT_GENERAL;
    } else if (rc != 0) {
        out_error("MONITOR_FAILED", "Monitoring stopped unexpectedly");
    }

    watcher_cleanup();
    logger_close();
    out_status("STOPPED");
    return rc;
}
