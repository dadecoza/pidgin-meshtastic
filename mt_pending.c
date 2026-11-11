#include "mt_pending.h"
void mt_pending_free(MtPending *p)
{
    if (!p) return;
    if (p->destroy_state) p->destroy_state(p->state);
    g_free(p->peer);
    g_free(p);
}
GHashTable *mt_pending_new(void)
{
    return g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, (GDestroyNotify)mt_pending_free);
}
uint32_t mt_pending_id(GHashTable *registry)
{
    uint32_t id;
    do { id = g_random_int(); } while (!id || g_hash_table_lookup(registry, GUINT_TO_POINTER(id)));
    return id;
}
gboolean mt_pending_add(GHashTable *registry, MtPending *p)
{
    if (!p || !p->id || g_hash_table_size(registry) >= 1024 ||
        g_hash_table_lookup(registry, GUINT_TO_POINTER(p->id))) return FALSE;
    g_hash_table_insert(registry, GUINT_TO_POINTER(p->id), p);
    return TRUE;
}
MtPending *mt_pending_take(GHashTable *registry, uint32_t id)
{
    MtPending *p = g_hash_table_lookup(registry, GUINT_TO_POINTER(id));
    if (p) g_hash_table_steal(registry, GUINT_TO_POINTER(id));
    return p;
}
GList *mt_pending_expire(GHashTable *registry, gint64 now)
{
    GHashTableIter it;
    gpointer value;
    GList *expired = NULL;
    g_hash_table_iter_init(&it, registry);
    while (g_hash_table_iter_next(&it, NULL, &value)) {
        MtPending *p = value;
        if (p->deadline <= now) {
            g_hash_table_iter_steal(&it);
            expired = g_list_prepend(expired, p);
        }
    }
    return expired;
}
