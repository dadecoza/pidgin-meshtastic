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
    int pair[2];
    uint8_t bytes[1024];
    meshtastic_ToRadio radio = meshtastic_ToRadio_init_zero;
    pb_istream_t stream;
    int n;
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
    g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), ==, 0);
    mta->fd = pair[0]; mta->is_socket = TRUE;
    text[233] = 0;
    g_assert_cmpint(mt_send_text(mta, text, 42, 0), >, 0);
    n = read(pair[1], bytes, sizeof bytes); g_assert_cmpint(n, >, 4);
    stream = pb_istream_from_buffer(bytes + 4, n - 4);
    g_assert_true(pb_decode(&stream, meshtastic_ToRadio_fields, &radio));
    g_assert_cmpuint(radio.packet.decoded.payload.size, ==, 233);
    mt_close(&gc); close(pair[1]);
}
static void admin_requests(void)
{
    PurpleAccount account; PurpleConnection gc;
    PurpleBuddy buddy = {0}; MeshtasticBuddy mb = {0};
    MeshtasticAccount *mta;
    int pair[2];
    GHashTableIter it; gpointer value;
    uint32_t device = 0, lora = 0;
    meshtastic_MeshPacket packet = meshtastic_MeshPacket_init_zero;
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    pb_ostream_t stream;
    init(&account, &gc); mta = gc.proto_data;
    g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), ==, 0);
    mta->fd = pair[0]; mta->is_socket = TRUE;
    buddy.node.type = PURPLE_BLIST_BUDDY_NODE; buddy.account = &account;
    buddy.name = "!0000002a"; buddy.proto_data = &mb; mb.id = 42;
    root = &buddy.node;
    completions = 0;
    mta->cb_config = completed;
    g_assert_cmpint(mt_request_config(mta, 42, meshtastic_AdminMessage_ConfigType_DEVICE_CONFIG), >, 0);
    mta->cb_config = completed;
    g_assert_cmpint(mt_request_config(mta, 42, meshtastic_AdminMessage_ConfigType_LORA_CONFIG), >, 0);
    g_hash_table_iter_init(&it, mta->pending);
    while (g_hash_table_iter_next(&it, NULL, &value)) {
        MtPending *p = value; MtRequestState *state = p->state;
        if (state->subtype == meshtastic_AdminMessage_ConfigType_DEVICE_CONFIG) device = p->id;
        else lora = p->id;
    }
    g_assert_cmpuint(device, !=, lora);
    admin.which_payload_variant = meshtastic_AdminMessage_get_config_response_tag;
    admin.get_config_response.which_payload_variant = meshtastic_Config_lora_tag;
    packet.decoded.request_id = device; packet.from = 42;
    stream = pb_ostream_from_buffer(packet.decoded.payload.bytes, sizeof packet.decoded.payload.bytes);
    g_assert_true(pb_encode(&stream, meshtastic_AdminMessage_fields, &admin));
    packet.decoded.payload.size = stream.bytes_written;
    mt_handle_admin_app(mta, &packet); /* correct ID, wrong config subtype */
    g_assert_cmpuint(completions, ==, 0);
    packet.decoded.request_id = lora; packet.from = 66;
    mt_handle_admin_app(mta, &packet); /* correct ID, wrong node */
    g_assert_cmpuint(completions, ==, 0);
    packet.from = 42; mt_handle_admin_app(mta, &packet);
    mt_handle_admin_app(mta, &packet); /* duplicate */
    g_assert_cmpuint(completions, ==, 1);
    g_assert_cmpuint(g_hash_table_size(mta->pending), ==, 1);
    root = NULL; buddy.proto_data = NULL;
    mt_close(&gc); close(pair[1]);
}
static void serial_connection(void)
{
    PurpleAccount account; PurpleConnection gc;
    MeshtasticAccount *mta;
    int master, fd;
    init(&account, &gc); mta = gc.proto_data;
    master = posix_openpt(O_RDWR | O_NOCTTY);
    g_assert_cmpint(master, >=, 0);
    g_assert_cmpint(grantpt(master), ==, 0); g_assert_cmpint(unlockpt(master), ==, 0);
    g_assert_cmpint(mt_connect(mta, ptsname(master), meshtastic_serial_connection), ==, 0);
    fd = mta->fd;
    g_assert_true((fcntl(fd, F_GETFL) & O_NONBLOCK) != 0);
    mt_close(&gc); close(master);
    g_assert_cmpint(fcntl(fd, F_GETFD), ==, -1);
    g_assert_cmpuint(g_hash_table_size(sources), ==, 0);
}
static MeshtasticConfigFields *form(MeshtasticAccount *mta, PurpleBuddy *buddy, size_t size)
{
    MeshtasticConfigFields *cf = g_new0(MeshtasticConfigFields, 1);
    cf->mta = mta; cf->buddy = buddy; cf->config = g_malloc0(size);
    cf->fields = purple_request_fields_new();
    mta->dialogs = g_list_prepend(mta->dialogs, cf);
    return cf;
}
static void configuration(void)
{
    PurpleAccount account; PurpleConnection gc;
    PurpleBuddy buddy = {0}; MeshtasticBuddy mb = {0};
    MeshtasticAccount *mta; MeshtasticConfigFields *cf;
    PurpleRequestFields *fields; PurpleRequestFieldGroup *group;
    const char *names[] = {"primary_admin_key", "secondary_admin_key", "tertiary_admin_key"};
    int pair[2], n; unsigned i;
    uint8_t bytes[1024], key[32];
    meshtastic_ToRadio radio = meshtastic_ToRadio_init_zero;
    meshtastic_AdminMessage admin = meshtastic_AdminMessage_init_zero;
    pb_istream_t stream;
    init(&account, &gc); mta = gc.proto_data;
    g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), ==, 0);
    mta->fd = pair[0]; mta->is_socket = TRUE;
    buddy.proto_data = &mb; mb.id = 42;
    cf = form(mta, &buddy, sizeof(meshtastic_Config)); fields = cf->fields;
    group = purple_request_field_group_new(NULL);
    purple_request_field_group_add_field(group, purple_request_field_string_new("public_key", "Key", "", FALSE));
    purple_request_field_group_add_field(group, purple_request_field_string_new("private_key", "Key", "", FALSE));
    purple_request_field_group_add_field(group, purple_request_field_bool_new("admin_channel_enabled", "Admin", FALSE));
    for (i = 0; i < 3; i++) {
        char *encoded;
        memset(key, i + 1, sizeof key); encoded = g_base64_encode(key, sizeof key);
        purple_request_field_group_add_field(group, purple_request_field_string_new(names[i], names[i], encoded, FALSE));
        g_free(encoded);
    }
    purple_request_fields_add_group(fields, group);
    mt_save_security_config(cf);
    g_assert_null(mta->dialogs);
    n = read(pair[1], bytes, sizeof bytes); g_assert_cmpint(n, >, 4);
    stream = pb_istream_from_buffer(bytes + 4, n - 4);
    g_assert_true(pb_decode(&stream, meshtastic_ToRadio_fields, &radio));
    stream = pb_istream_from_buffer(radio.packet.decoded.payload.bytes, radio.packet.decoded.payload.size);
    g_assert_true(pb_decode(&stream, meshtastic_AdminMessage_fields, &admin));
    g_assert_cmpuint(admin.set_config.payload_variant.security.admin_key_count, ==, 3);
    for (i = 0; i < 3; i++) {
        g_assert_cmpuint(admin.set_config.payload_variant.security.admin_key[i].size, ==, 32);
        g_assert_cmpuint(admin.set_config.payload_variant.security.admin_key[i].bytes[0], ==, i + 1);
    }
    purple_request_fields_destroy(fields);
    g_hash_table_remove_all(mta->pending);
    cf = form(mta, &buddy, sizeof(meshtastic_Config)); fields = cf->fields;
    group = purple_request_field_group_new(NULL);
    purple_request_field_group_add_field(group, purple_request_field_string_new("public_key", "Key", "", FALSE));
    purple_request_field_group_add_field(group, purple_request_field_string_new("private_key", "Key", "!!!!", FALSE));
    purple_request_fields_add_group(fields, group);
    mt_save_security_config(cf);
    g_assert_cmpuint(g_hash_table_size(mta->pending), ==, 0);
    g_assert_cmpuint(mta->output->len, ==, 0);
    purple_request_fields_destroy(fields);
    mt_close(&gc); close(pair[1]);
}
static void compatibility(void)
{
    PurpleAccount account; PurpleConnection gc;
    MeshtasticAccount *mta;
    int pair[2], n;
    uint8_t bytes[1024];
    meshtastic_FromRadio response = meshtastic_FromRadio_init_zero;
    meshtastic_ToRadio request = meshtastic_ToRadio_init_zero;
    pb_istream_t stream;
    const uint8_t malformed[] = {0x1a, 0x05, 0x08, 0x01};
    init(&account, &gc); mta = gc.proto_data;
    g_assert_cmpint(socketpair(AF_UNIX, SOCK_STREAM, 0, pair), ==, 0);
    mta->fd = pair[0]; mta->is_socket = TRUE;
    g_assert_cmpint(mt_request_initial_config(mta), >, 0);
    n = read(pair[1], bytes, sizeof bytes); g_assert_cmpint(n, >, 4);
    g_assert_cmpuint(((unsigned)bytes[2] << 8) | bytes[3], ==, (unsigned)n - 4);
    /* An unknown varint field must not break old-schema decoding. */
    bytes[n++] = 0xa0; bytes[n++] = 0x06; bytes[n++] = 0x01;
    stream = pb_istream_from_buffer(bytes + 4, n - 4);
    g_assert_true(pb_decode(&stream, meshtastic_ToRadio_fields, &request));
    g_assert_cmpuint(request.want_config_id, ==, mta->config_nonce);
    response.config_complete_id = mta->config_nonce + 1;
    mt_handle_config_complete(mta, &response);
    g_assert_false(mta->got_config);
    g_assert_cmpuint(g_hash_table_size(mta->pending), ==, 1);
    mta->id = 123;
    mt_frame_received(mta, malformed, sizeof malformed);
    g_assert_cmpuint(mta->id, ==, 123); /* Failed decode cannot apply partial my_info. */
    mt_close(&gc); close(pair[1]);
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
    g_test_add_func("/plugin/admin-requests", admin_requests);
    g_test_add_func("/plugin/serial-connection", serial_connection);
    g_test_add_func("/plugin/configuration", configuration);
    g_test_add_func("/plugin/compatibility", compatibility);
    { int result = g_test_run(); g_hash_table_destroy(sources); return result; }
}
