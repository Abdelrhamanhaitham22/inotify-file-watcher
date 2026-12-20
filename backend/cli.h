/* cli.h - command-line parsing and validation */
#ifndef CLI_H
#define CLI_H

#include <limits.h>

/* Process exit codes (PRD section 10.5) */
#define EXIT_OK            0
#define EXIT_GENERAL       1
#define EXIT_BAD_ARGS      2   /* invalid arguments or directory */
#define EXIT_PERMISSION    3
#define EXIT_INOTIFY_INIT  4
#define EXIT_WATCH_ADD     5

#define CLI_PROCEED (-1)       /* cli_parse: continue running */

typedef struct {
    char dir[PATH_MAX];        /* resolved absolute path of watched dir */
    char log_path[PATH_MAX];
    int  log_enabled;
    int  recursive;            /* -r / --recursive (P2 feature) */
} cli_options_t;

/* Parse and validate. Returns CLI_PROCEED, or an exit code to exit with
 * (0 for --help). Errors are reported as JSON on stdout + text on stderr. */
int cli_parse(int argc, char **argv, cli_options_t *opt);

#endif
