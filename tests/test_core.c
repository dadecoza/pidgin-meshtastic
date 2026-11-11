#include <glib.h>
#include <string.h>
#include "mt_safety.h"
#include "mt_framing.h"
#include "mt_pending.h"
static void safety(void)
{
    char dest[4] = "old";
    unsigned char too_big[33] = {0};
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
    encoded = g_base64_encode(too_big, sizeof too_big);
    g_assert_false(mt_decode_key(encoded, key, sizeof key, &size, FALSE)); g_free(encoded);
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
typedef struct { unsigned count; size_t length; } Frames;
static void frame(void *context, const uint8_t *payload, size_t length)
{
    Frames *f = context;
    if (!length) return;
    g_assert_cmpuint(payload[0], ==, 42);
    f->count++; f->length = length;
}
static void framing(void)
{
    MtFrameParser p = {0};
    Frames f = {0};
    uint8_t valid[] = {0x94, 0xc3, 0, 2, 42, 7};
    uint8_t noise[] = {1, 0x94, 0x94, 3, 0x94, 0xc3, 0xff, 0xff, 0x94, 0xc3, 0, 0};
    unsigned i;
    mt_frame_feed(&p, valid, sizeof valid, frame, &f);
    g_assert_cmpuint(f.count, ==, 1);
    for (i = 0; i < sizeof valid; i++) mt_frame_feed(&p, valid + i, 1, frame, &f);
    g_assert_cmpuint(f.count, ==, 2);
    mt_frame_feed(&p, valid, 5, frame, &f);
    g_assert_cmpuint(f.count, ==, 2);
    mt_frame_feed(&p, valid + 5, 1, frame, &f);
    g_assert_cmpuint(f.count, ==, 3);
    mt_frame_feed(&p, noise, sizeof noise, frame, &f);
    mt_frame_feed(&p, valid, sizeof valid, frame, &f);
    g_assert_cmpuint(f.count, ==, 4);
    { uint8_t pair[12]; memcpy(pair, valid, 6); memcpy(pair + 6, valid, 6);
      mt_frame_feed(&p, pair, sizeof pair, frame, &f); }
    g_assert_cmpuint(f.count, ==, 6);
    for (i = 1; i < sizeof valid; i++) {
        mt_frame_feed(&p, valid, i, frame, &f);
        mt_frame_reset(&p);
        mt_frame_feed(&p, valid, sizeof valid, frame, &f);
    }
    g_assert_cmpuint(f.count, ==, 11);
    g_assert_cmpuint(f.length, ==, 2);
    {
        uint8_t max[MT_FRAME_CAPACITY + 4] = {0x94, 0xc3, 2, 0, 42};
        mt_frame_feed(&p, max, sizeof max, frame, &f);
        g_assert_cmpuint(f.length, ==, MT_FRAME_CAPACITY);
    }
}
static unsigned destroyed;
static void destroy_state(gpointer data) { destroyed++; g_free(data); }
static MtPending *request(uint32_t id, gint64 deadline)
{
    MtPending *p = g_new0(MtPending, 1);
    p->id = id; p->deadline = deadline;
    p->state = g_malloc0(4); p->destroy_state = destroy_state;
    return p;
}
static void pending(void)
{
    GHashTable *registry = mt_pending_new();
    MtPending *p, *duplicate;
    GList *expired;
    destroyed = 0;
    g_assert_true(mt_pending_add(registry, request(10, 100)));
    g_assert_true(mt_pending_add(registry, request(20, 200)));
    duplicate = request(10, 300);
    g_assert_false(mt_pending_add(registry, duplicate)); mt_pending_free(duplicate);
    g_assert_cmpuint(mt_pending_id(registry), !=, 0);
    p = mt_pending_take(registry, 20); g_assert_nonnull(p); mt_pending_free(p);
    g_assert_null(mt_pending_take(registry, 20));
    g_assert_null(mt_pending_take(registry, 99));
    expired = mt_pending_expire(registry, 99); g_assert_null(expired);
    expired = mt_pending_expire(registry, 100);
    g_assert_cmpuint(g_list_length(expired), ==, 1);
    mt_pending_free(expired->data); g_list_free(expired);
    g_assert_cmpuint(g_hash_table_size(registry), ==, 0);
    g_assert_true(mt_pending_add(registry, request(30, 300)));
    g_hash_table_destroy(registry);
    g_assert_cmpuint(destroyed, ==, 4);
}
int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/core/safety", safety);
    g_test_add_func("/core/framing", framing);
    g_test_add_func("/core/pending", pending);
    return g_test_run();
}
