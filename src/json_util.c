#include "json_util.h"

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void jbuf_init(JsonBuf *jb) {
    jb->cap = 4096;
    jb->len = 0;
    jb->data = malloc(jb->cap);
    if (jb->data) jb->data[0] = '\0';
}

void jbuf_free(JsonBuf *jb) {
    free(jb->data);
    jb->data = NULL;
    jb->len = jb->cap = 0;
}

static void jbuf_ensure(JsonBuf *jb, size_t extra) {
    if (!jb->data) return;
    if (jb->len + extra + 1 <= jb->cap) return;
    size_t new_cap = jb->cap * 2;
    while (new_cap < jb->len + extra + 1) new_cap *= 2;
    char *p = realloc(jb->data, new_cap);
    if (!p) return;
    jb->data = p;
    jb->cap = new_cap;
}

void jbuf_append(JsonBuf *jb, const char *str) {
    if (!str || !jb->data) return;
    size_t slen = strlen(str);
    jbuf_ensure(jb, slen);
    if (jb->len + slen + 1 <= jb->cap) {
        memcpy(jb->data + jb->len, str, slen + 1);
        jb->len += slen;
    }
}

void jbuf_appendf(JsonBuf *jb, const char *fmt, ...) {
    char tmp[2048];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, args);
    va_end(args);
    if (n > 0) {
        jbuf_append(jb, tmp);
    }
}

void jbuf_append_str(JsonBuf *jb, const char *str) {
    jbuf_append(jb, "\"");
    if (str) {
        for (const unsigned char *p = (const unsigned char *)str; *p; ++p) {
            switch (*p) {
                case '"':  jbuf_append(jb, "\\\""); break;
                case '\\': jbuf_append(jb, "\\\\"); break;
                case '\b': jbuf_append(jb, "\\b"); break;
                case '\f': jbuf_append(jb, "\\f"); break;
                case '\n': jbuf_append(jb, "\\n"); break;
                case '\r': jbuf_append(jb, "\\r"); break;
                case '\t': jbuf_append(jb, "\\t"); break;
                default:
                    if (*p < 0x20) {
                        jbuf_appendf(jb, "\\u%04x", *p);
                    } else {
                        char ch[2] = {(char)*p, '\0'};
                        jbuf_append(jb, ch);
                    }
                    break;
            }
        }
    }
    jbuf_append(jb, "\"");
}

static const char *find_key_value(const char *json, const char *key) {
    if (!json || !key) return NULL;
    char pattern[128];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    size_t plen = strlen(pattern);

    const char *p = json;
    int in_string = 0;
    while (*p) {
        if (*p == '"' && (p == json || p[-1] != '\\')) {
            if (!in_string && strncmp(p, pattern, plen) == 0) {
                const char *after = p + plen;
                while (*after && isspace((unsigned char)*after)) after++;
                if (*after == ':') {
                    after++;
                    while (*after && isspace((unsigned char)*after)) after++;
                    return after;
                }
            }
            in_string = !in_string;
        }
        p++;
    }
    return NULL;
}

int json_get_string(const char *json, const char *key, char *out, size_t out_size) {
    if (!out || out_size == 0) return 0;
    out[0] = '\0';
    const char *val = find_key_value(json, key);
    if (!val || *val != '"') return 0;
    val++; /* skip opening quote */
    size_t idx = 0;
    while (*val && *val != '"') {
        if (*val == '\\' && val[1] != '\0') {
            val++;
            char c = *val;
            if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r';
            else if (c == 't') c = '\t';
            if (idx + 1 < out_size) out[idx++] = c;
        } else {
            if (idx + 1 < out_size) out[idx++] = *val;
        }
        val++;
    }
    out[idx] = '\0';
    return 1;
}

int json_get_int(const char *json, const char *key, int *out) {
    const char *val = find_key_value(json, key);
    if (!val) return 0;
    if (*val == '"') val++;
    char *endptr = NULL;
    errno = 0;
    long v = strtol(val, &endptr, 10);
    if (errno != 0 || endptr == val) return 0;
    *out = (int)v;
    return 1;
}

int json_get_double(const char *json, const char *key, double *out) {
    const char *val = find_key_value(json, key);
    if (!val) return 0;
    if (*val == '"') val++;
    char *endptr = NULL;
    errno = 0;
    double v = strtod(val, &endptr);
    if (errno != 0 || endptr == val) return 0;
    *out = v;
    return 1;
}

const char *json_find_array_start(const char *json, const char *key) {
    const char *val = find_key_value(json, key);
    if (!val || *val != '[') return NULL;
    return val + 1;
}

const char *json_next_object(const char *cursor, char *obj_buf, size_t obj_size) {
    if (!cursor || !obj_buf || obj_size == 0) return NULL;
    const char *p = cursor;
    while (*p && *p != '{' && *p != ']') p++;
    if (*p != '{') return NULL;

    int depth = 0;
    int in_string = 0;
    const char *start = p;
    while (*p) {
        if (*p == '"' && (p == start || p[-1] != '\\')) {
            in_string = !in_string;
        } else if (!in_string) {
            if (*p == '{') depth++;
            else if (*p == '}') {
                depth--;
                if (depth == 0) {
                    size_t len = (size_t)(p - start + 1);
                    if (len >= obj_size) len = obj_size - 1;
                    memcpy(obj_buf, start, len);
                    obj_buf[len] = '\0';
                    return p + 1;
                }
            }
        }
        p++;
    }
    return NULL;
}
