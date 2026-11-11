#include "mt_safety.h"
#include <string.h>
#include <math.h>
#include <errno.h>

gboolean mt_copy_string(char *dest, size_t capacity, const char *src)
{
    size_t n;
    if (!dest || !capacity || !src) return FALSE;
    for (n = 0; n < capacity && src[n]; ++n) {}
    if (n == capacity || !g_utf8_validate(src, n, NULL)) return FALSE;
    memcpy(dest, src, n + 1);
    return TRUE;
}

gboolean mt_decode_key(const char *src, unsigned char *dest, size_t capacity,
                       size_t *size, gboolean psk)
{
    gsize n, decoded_size;
    guchar *decoded;
    gchar *canonical;
    gboolean valid;
    if (!src || !dest || !size) return FALSE;
    /* Bound allocation before calling GLib's deliberately permissive decoder. */
    for (n = 0; n <= 44 && src[n]; ++n) {}
    if (n > 44 || n % 4) return FALSE;
    decoded = g_base64_decode(src, &decoded_size);
    canonical = g_base64_encode(decoded, decoded_size);
    valid = strcmp(src, canonical) == 0 && decoded_size <= capacity &&
        (psk ? (decoded_size == 0 || decoded_size == 1 || decoded_size == 16 || decoded_size == 32)
             : (decoded_size == 0 || decoded_size == 32));
    if (valid) {
        memset(dest, 0, capacity);
        memcpy(dest, decoded, decoded_size);
        *size = decoded_size;
    }
    memset(decoded, 0, decoded_size);
    g_free(decoded);
    g_free(canonical);
    return valid;
}

char *mt_text_from_bytes(const unsigned char *data, size_t size, size_t capacity)
{
    if (!data || size > capacity || memchr(data, 0, size) ||
        !g_utf8_validate((const char *)data, size, NULL)) return NULL;
    return g_strndup((const char *)data, size);
}

gboolean mt_parse_number(const char *src, double min, double max, double *value)
{
    char *end;
    double v;
    if (!src || !*src || !value) return FALSE;
    errno = 0;
    v = g_ascii_strtod(src, &end);
    if (end == src || *end || errno || !isfinite(v) || v < min || v > max) return FALSE;
    *value = v;
    return TRUE;
}
