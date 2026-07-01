// src/catalog/playlist.c — see playlist.h. Pure line scanner, no allocation.
#include "catalog/playlist.h"
#include <string.h>
#include <strings.h>   // strcasecmp
#include <ctype.h>
#include <stdlib.h>    // atoi

static void trim(char *s) {   // strip leading/trailing whitespace in place
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
}

void playlist_parse(const char *text, Playlist *out) {
    memset(out, 0, sizeof *out);
    out->dwell_s = PLAYLIST_DWELL_DEFAULT;
    if (!text) return;

    const char *p = text;
    while (*p) {
        char line[256];
        int k = 0;
        while (*p && *p != '\n' && k < (int)sizeof line - 1) line[k++] = *p++;
        line[k] = 0;
        if (*p == '\n') p++;

        char *hash = strchr(line, '#');   // strip trailing comment
        if (hash) *hash = 0;
        trim(line);
        if (line[0] == 0) continue;

        if (out->n == 0 && strncmp(line, "name:", 5) == 0) {
            char *v = line + 5; trim(v);
            strncpy(out->name, v, PLAYLIST_NAME_MAX - 1);
            continue;
        }
        if (out->n == 0 && strncmp(line, "dwell:", 6) == 0) {
            char *v = line + 6; trim(v);
            if (strcasecmp(v, "hold") == 0) { out->dwell_hold = true; }
            else { out->dwell_hold = false; out->dwell_s = (uint16_t)atoi(v); }
            continue;
        }

        // entry line: strip a trailing ".txt"
        size_t l = strlen(line);
        if (l > 4 && strcasecmp(line + l - 4, ".txt") == 0) { line[l - 4] = 0; }
        if (out->n >= PLAYLIST_MAX_ENTRIES) { out->truncated = true; continue; }
        strncpy(out->entries[out->n], line, PLAYLIST_ENTRY_MAX - 1);
        out->n++;
    }
}
