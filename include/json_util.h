#ifndef JSON_UTIL_H
#define JSON_UTIL_H

#include <stddef.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} JsonBuf;

void jbuf_init(JsonBuf *jb);
void jbuf_free(JsonBuf *jb);
void jbuf_append(JsonBuf *jb, const char *str);
void jbuf_appendf(JsonBuf *jb, const char *fmt, ...);
void jbuf_append_str(JsonBuf *jb, const char *str);

/* Lightweight JSON object field extractors for flat request bodies */
int json_get_string(const char *json, const char *key, char *out, size_t out_size);
int json_get_int(const char *json, const char *key, int *out);
int json_get_double(const char *json, const char *key, double *out);

/* Locate a JSON array property (e.g. "records":[...]) and iterate objects */
const char *json_find_array_start(const char *json, const char *key);
const char *json_next_object(const char *cursor, char *obj_buf, size_t obj_size);

#endif /* JSON_UTIL_H */
