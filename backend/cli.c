/* cli.c - argument parsing, directory validation, error reporting */
#define _GNU_SOURCE
#include "cli.h"
#include "logger.h"
#include "output.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void usage(FILE *f, const char *prog)
{
    fprintf(f,
        "Usage: %s [options] <directory>\n"
        "Options:\n"
        "  --log FILE   log file path (default: %s)\n"
        "  --no-log     disable persistent logging\n"
        "  -r, --recursive  reserved (not enabled)\n"
        "  -h, --help   show this help\n", prog, LOGGER_DEFAULT_PATH);
}

static int fail(int code, const char *err_code, const char *fmt, const char *arg)
{
    char msg[PATH_MAX + 128];
    snprintf(msg, sizeof msg, fmt, arg ? arg : "");
    out_error(err_code, msg);                 /* protocol message (stdout) */
    fprintf(stderr, "watcher: %s\n", msg);    /* diagnostic (stderr)       */
    return code;
}

static int validate_dir(const char *path, char *resolved)
{
    struct stat st;
    if (stat(path, &st) != 0) {
        if (errno == EACCES)
            return fail(EXIT_PERMISSION, "PERMISSION_DENIED",
                        "Permission denied: %s", path);
        return fail(EXIT_BAD_ARGS, "INVALID_PATH",
                    "Directory does not exist: %s", path);
    }
    if (!S_ISDIR(st.st_mode))
        return fail(EXIT_BAD_ARGS, "INVALID_PATH", "Not a directory: %s", path);
    if (access(path, R_OK | X_OK) != 0)
        return fail(EXIT_PERMISSION, "PERMISSION_DENIED",
                    "Permission denied: %s", path);
    if (!realpath(path, resolved))
        return fail(EXIT_BAD_ARGS, "INVALID_PATH",
                    "Cannot resolve path: %s", path);
    return CLI_PROCEED;
}

int cli_parse(int argc, char **argv, cli_options_t *opt)
{
    const char *dir = NULL;
    const char *prog = argc > 0 ? argv[0] : "watcher";

    memset(opt, 0, sizeof *opt);
    opt->log_enabled = 1;
    snprintf(opt->log_path, sizeof opt->log_path, "%s", LOGGER_DEFAULT_PATH);

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            usage(stdout, prog);
            return EXIT_OK;
        } else if (!strcmp(argv[i], "--no-log")) {
            opt->log_enabled = 0;
        } else if (!strcmp(argv[i], "-r") || !strcmp(argv[i], "--recursive")) {
            return fail(EXIT_BAD_ARGS, "UNSUPPORTED_OPTION", "Recursive monitoring is not enabled%s", "");
        } else if (!strcmp(argv[i], "--log")) {
            if (++i >= argc)
                return fail(EXIT_BAD_ARGS, "INVALID_ARGS",
                            "Option --log requires a file path%s", "");
            snprintf(opt->log_path, sizeof opt->log_path, "%s", argv[i]);
        } else if (argv[i][0] == '-' && argv[i][1] != '\0') {
            usage(stderr, prog);
            return fail(EXIT_BAD_ARGS, "INVALID_ARGS",
                        "Unknown option: %s", argv[i]);
        } else if (dir) {
            usage(stderr, prog);
            return fail(EXIT_BAD_ARGS, "INVALID_ARGS",
                        "Only one directory can be monitored (extra: %s)", argv[i]);
        } else {
            dir = argv[i];
        }
    }

    if (!dir) {
        usage(stderr, prog);
        return fail(EXIT_BAD_ARGS, "INVALID_ARGS", "Missing directory argument%s", "");
    }

    int rc = validate_dir(dir, opt->dir);
    if (rc != CLI_PROCEED) return rc;

    if (opt->log_enabled) {
        int inside = logger_path_inside_dir(opt->log_path, opt->dir);
        if (inside < 0)
            return fail(EXIT_BAD_ARGS, "LOG_PATH_INVALID", "Cannot validate log path: %s", opt->log_path);
        if (inside == 1)
            return fail(EXIT_BAD_ARGS, "LOG_INSIDE_WATCHED",
                        "Log file must be outside the monitored directory: %s",
                        opt->log_path);
    }
    return CLI_PROCEED;
}
