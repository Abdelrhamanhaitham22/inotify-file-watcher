/* output.c - JSON Lines output on stdout. stdout carries protocol messages
 * ONLY; diagnostics go to stderr. */
#include "output.h"

void json_write_string(FILE *f, const char *s)
{
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        switch (*p) {
        case '"':  fputs("\\\"", f); break;
        case '\\': fputs("\\\\", f); break;
        case '\n': fputs("\\n", f);  break;
        case '\r': fputs("\\r", f);  break;
        case '\t': fputs("\\t", f);  break;
        default:
            if (*p < 0x20) fprintf(f, "\\u%04x", *p);
            else           fputc(*p, f);
        }
    }
    fputc('"', f);
}

int json_write_event(FILE *f, const char *event, const char *filename,
                     const char *path, const char *timestamp)
{
    fputs("{\"type\":\"event\",\"event\":", f);   json_write_string(f, event);
    fputs(",\"filename\":", f);                  json_write_string(f, filename);
    fputs(",\"path\":", f);                      json_write_string(f, path);
    fputs(",\"timestamp\":", f);                 json_write_string(f, timestamp);
    fputs("}\n", f);
    return ferror(f) ? -1 : 0;
}

int out_event(const char *event, const char *filename, const char *path,
              const char *timestamp)
{
    int r = json_write_event(stdout, event, filename, path, timestamp);
    return (fflush(stdout) == 0 && r == 0) ? 0 : -1;   /* flush every message */
}

int out_status(const char *status)
{
    fputs("{\"type\":\"status\",\"status\":", stdout);
    json_write_string(stdout, status);
    fputs("}\n", stdout);
    return fflush(stdout) == 0 ? 0 : -1;
}

int out_error(const char *code, const char *message)
{
    fputs("{\"type\":\"error\",\"code\":", stdout);
    json_write_string(stdout, code);
    fputs(",\"message\":", stdout);
    json_write_string(stdout, message);
    fputs("}\n", stdout);
    return fflush(stdout) == 0 ? 0 : -1;
}
