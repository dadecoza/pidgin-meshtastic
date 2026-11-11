#ifndef MT_SAFETY_H
#define MT_SAFETY_H
#include <glib.h>
#include <stddef.h>
#include <stdint.h>
gboolean mt_copy_string(char *dest, size_t capacity, const char *src);
gboolean mt_decode_key(const char *src, unsigned char *dest, size_t capacity,
                       size_t *size, gboolean psk);
char *mt_text_from_bytes(const unsigned char *data, size_t size, size_t capacity);
gboolean mt_parse_number(const char *src, double min, double max, double *value);
#endif
