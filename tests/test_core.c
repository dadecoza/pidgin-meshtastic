#include <glib.h>
#include <string.h>
#include "mt_safety.h"
static void safety(void)
{
    char dest[4] = "old";
    unsigned char key[32] = {1}, data[] = {'a', 'b', 'c'};
    size_t size = 99;
    char *encoded, *text;
    double value;
    g_assert_true(mt_copy_string(dest, sizeof dest, "abc"));
    g_assert_false(mt_copy_string(dest, sizeof dest, "abcd"));
    g_assert_cmpstr(dest, ==, "abc");
    g_assert_false(mt_copy_string(dest, sizeof dest, NULL));
    g_assert_false(mt_decode_key("!!!!", key, sizeof key, &size, FALSE));
    g_assert_cmpuint(size, ==, 99);
    encoded = g_base64_encode(key, sizeof key);
    g_assert_true(mt_decode_key(encoded, key, sizeof key, &size, FALSE));
    g_assert_cmpuint(size, ==, 32);
    g_free(encoded);
    encoded = g_base64_encode(key, sizeof key);
    g_assert_false(mt_decode_key(encoded, key, 16, &size, FALSE));
    g_free(encoded);
    g_assert_false(mt_decode_key(NULL, key, sizeof key, &size, FALSE));
    g_assert_false(mt_decode_key("YQ==", key, sizeof key, &size, FALSE));
    g_assert_true(mt_decode_key("YQ==", key, sizeof key, &size, TRUE));
    g_assert_false(mt_decode_key("YR==", key, sizeof key, &size, TRUE));
    text = mt_text_from_bytes(data, sizeof data, sizeof data);
    g_assert_cmpstr(text, ==, "abc"); g_free(text);
    g_assert_null(mt_text_from_bytes(data, 4, sizeof data));
    data[1] = 0; g_assert_null(mt_text_from_bytes(data, 3, 3));
    data[1] = 0xff; g_assert_null(mt_text_from_bytes(data, 3, 3));
    g_assert_true(mt_parse_number("90", -90, 90, &value));
    g_assert_false(mt_parse_number("nan", -90, 90, &value));
    g_assert_false(mt_parse_number("91", -90, 90, &value));
    g_assert_false(mt_parse_number("2junk", -90, 90, &value));
}
int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/core/safety", safety);
    return g_test_run();
}
