/* Exercise the actual plugin functions without loading a UI or touching radios.
 * The only wrapped APIs are the UI's watches, notifications and buddy-list root. */
#define _DEFAULT_SOURCE
#define _XOPEN_SOURCE 600
#include "../meshtastic.c"
#include <eventloop.h>

static GHashTable *sources;
static guint next_source;
static unsigned errors, completions;
static PurpleBlistNode *root;
PurpleBlistNode *__wrap_purple_blist_get_root(void) { return root; }
void __wrap_purple_request_close_with_handle(void *handle) { (void)handle; }
void __wrap_purple_connection_error_reason(PurpleConnection *gc, PurpleConnectionError reason, const char *description)
{ (void)gc; (void)reason; (void)description; errors++; }
void *__wrap_purple_notify_message(void *handle, PurpleNotifyMsgType type, const char *title,
    const char *primary, const char *secondary, PurpleNotifyCloseCallback callback, gpointer data)
{ (void)handle; (void)type; (void)title; (void)primary; (void)secondary; (void)callback; (void)data; return NULL; }
static guint add_timer(guint interval, GSourceFunc func, gpointer data)
{
    (void)interval; (void)func; (void)data;
    g_hash_table_add(sources, GUINT_TO_POINTER(++next_source)); return next_source;
}
static gboolean remove_source(guint id) { return g_hash_table_remove(sources, GUINT_TO_POINTER(id)); }
static guint add_input(int fd, PurpleInputCondition condition, PurpleInputFunction function, gpointer data)
{ (void)fd; (void)condition; (void)function; (void)data; return add_timer(0, NULL, NULL); }
static PurpleEventLoopUiOps loop = {
    .timeout_add = add_timer, .timeout_remove = remove_source,
    .input_add = add_input, .input_remove = remove_source, .timeout_add_seconds = add_timer
};
static void init(PurpleAccount *account, PurpleConnection *gc)
{
    memset(account, 0, sizeof(*account)); memset(gc, 0, sizeof(*gc));
    account->gc = gc; gc->account = account;
    account->username = "tester@/dev/test";
    mt_init_account(account);
}
static void lifecycle(void)
{
    unsigned i;
    for (i = 0; i < 100; i++) {
        PurpleAccount account; PurpleConnection gc;
        MeshtasticAccount *mta;
        int pair[2], fd;
        init(&account, &gc); mta = gc.proto_data;
        g_assert_cmpint(mta->fd, ==, -1);
        g_assert_cmpint(mt_connect(mta, "/this/path/does/not/exist", meshtastic_serial_connection), ==, 1);
        g_assert_cmpint(mta->fd, ==, -1);
        g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), ==, 0);
        mta->fd = fd = pair[0]; mta->is_socket = TRUE;
        gc.inpa = add_input(fd, PURPLE_INPUT_READ, mt_from_radio_cb, mta);
        mta->mt_initial_config_timeout = add_timer(100, (GSourceFunc)mt_request_initial_config_timed, mta);
        mta->mt_heartbeat_timeout = add_timer(100, (GSourceFunc)mt_heartbeat, mta);
        mta->mt_status_update_timeout = add_timer(100, (GSourceFunc)mt_update_statusses, mta);
        mta->pending_timeout = add_timer(100, mt_pending_tick, mta);
        {
            MeshtasticConfigFields *cf = g_new0(MeshtasticConfigFields, 1);
            MtPending *pending = g_new0(MtPending, 1);
            cf->mta = mta; cf->config = g_malloc0(32); cf->buddy_name = g_strdup("gone");
            mta->dialogs = g_list_prepend(mta->dialogs, cf);
            pending->id = 15; g_assert_true(mt_pending_add(mta->pending, pending));
        }
        mt_close(&gc);
        g_assert_null(gc.proto_data);
        g_assert_cmpuint(g_hash_table_size(sources), ==, 0);
        g_assert_cmpint(fcntl(fd, F_GETFD), ==, -1);
        mt_close(&gc); close(pair[1]);
    }
}
static void transport(void)
{
    PurpleAccount account; PurpleConnection gc;
    MeshtasticAccount *mta;
    int pair[2], n, size = 1024;
    uint8_t data[60000], output[60000];
    size_t used = 0;
    memset(data, 0xa5, sizeof data);
    init(&account, &gc); mta = gc.proto_data;
    g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), ==, 0);
    mta->fd = pair[0]; mta->is_socket = TRUE;
    fcntl(pair[0], F_SETFL, O_NONBLOCK); fcntl(pair[1], F_SETFL, O_NONBLOCK);
    setsockopt(pair[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof size);
    g_assert_cmpint(mt_write(mta, data, sizeof data), ==, sizeof data);
    g_assert_cmpuint(mta->output->len, >, 0);
    g_assert_cmpuint(mta->output_watch, !=, 0);
    while (used < sizeof data) {
        n = read(pair[1], output + used, sizeof output - used);
        if (n > 0) used += n;
        else g_assert_true(errno == EAGAIN || errno == EWOULDBLOCK);
        mt_output_ready(mta, pair[0], PURPLE_INPUT_WRITE);
    }
    g_assert_cmpmem(output, sizeof output, data, sizeof data);
    g_assert_cmpuint(mta->output->len, ==, 0);
    g_assert_cmpuint(mta->output_watch, ==, 0);
    close(pair[1]); mt_close(&gc);
}
static void completed(MeshtasticAccount *mta, meshtastic_MeshPacket *packet)
{ (void)mta; (void)packet; completions++; }
static void acknowledgements(void)
{
    PurpleAccount account; PurpleConnection gc;
    MeshtasticAccount *mta;
    meshtastic_MeshPacket packet = meshtastic_MeshPacket_init_zero;
    meshtastic_Routing routing = meshtastic_Routing_init_zero;
    pb_ostream_t stream;
    unsigned i;
    init(&account, &gc); mta = gc.proto_data; completions = 0;
    for (i = 1; i <= 3; i++) {
        MtPending *p = g_new0(MtPending, 1);
        MtRequestState *state = g_new0(MtRequestState, 1);
        p->id = i; p->destination = 42; p->deadline = G_MAXINT64;
        p->state = state; p->destroy_state = g_free; state->routing = completed;
        g_assert_true(mt_pending_add(mta->pending, p));
    }
    packet.from = 42;
    stream = pb_ostream_from_buffer(packet.decoded.payload.bytes, sizeof packet.decoded.payload.bytes);
    g_assert_true(pb_encode(&stream, meshtastic_Routing_fields, &routing));
    packet.decoded.payload.size = stream.bytes_written;
    packet.decoded.request_id = 2; mt_handle_routing_app(mta, &packet);
    packet.decoded.request_id = 1; mt_handle_routing_app(mta, &packet);
    mt_handle_routing_app(mta, &packet);
    packet.decoded.request_id = 99; mt_handle_routing_app(mta, &packet);
    g_assert_cmpuint(completions, ==, 2);
    packet.decoded.request_id = 3; packet.from = 66; mt_handle_routing_app(mta, &packet);
    g_assert_cmpuint(g_hash_table_size(mta->pending), ==, 1);
    ((MtPending *)g_hash_table_lookup(mta->pending, GUINT_TO_POINTER(3)))->deadline = 0;
    mt_pending_tick(mta);
    g_assert_cmpuint(g_hash_table_size(mta->pending), ==, 0);
    mt_close(&gc);
}
static void boundaries(void)
{
    PurpleAccount account; PurpleConnection gc;
    MeshtasticAccount *mta;
    char *port = NULL;
    char text[239];
    init(&account, &gc); mta = gc.proto_data;
    account.username = "missing-delimiter";
    g_assert_cmpint(mt_get_connection(mta, &port), ==, -1); g_assert_null(port);
    account.username = "x@";
    g_assert_cmpint(mt_get_connection(mta, &port), ==, -1);
    account.username = "x@127.0.0.1";
    g_assert_cmpint(mt_get_connection(mta, &port), ==, meshtastic_socket_connection);
    g_assert_cmpstr(port, ==, "127.0.0.1"); g_free(port);
    memset(text, 'a', sizeof text); text[sizeof text - 1] = 0;
    g_assert_cmpint(mt_send_text(mta, text, 42, 0), ==, -E2BIG);
    g_assert_cmpint(mt_send_text(mta, NULL, 42, 0), ==, -E2BIG);
    g_assert_cmpuint(g_hash_table_size(mta->pending), ==, 0);
    mt_close(&gc);
}
int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    sources = g_hash_table_new(g_direct_hash, g_direct_equal);
    purple_eventloop_set_ui_ops(&loop);
    g_test_add_func("/plugin/lifecycle", lifecycle);
    g_test_add_func("/plugin/partial-writes", transport);
    g_test_add_func("/plugin/acknowledgements", acknowledgements);
    g_test_add_func("/plugin/boundaries", boundaries);
    { int result = g_test_run(); g_hash_table_destroy(sources); return result; }
}
