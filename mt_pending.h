#ifndef MT_PENDING_H
#define MT_PENDING_H
#include <glib.h>
#include <stdint.h>
typedef enum { MT_PENDING_DIRECT, MT_PENDING_CHANNEL, MT_PENDING_ADMIN, MT_PENDING_SYNC } MtOperation;
typedef struct {
    uint32_t id, destination, channel;
    MtOperation operation;
    gint64 created, deadline;
    char *peer;
    gpointer state;
    GDestroyNotify destroy_state;
} MtPending;
GHashTable *mt_pending_new(void);
void mt_pending_free(MtPending *request);
uint32_t mt_pending_id(GHashTable *registry);
gboolean mt_pending_add(GHashTable *registry, MtPending *request);
MtPending *mt_pending_take(GHashTable *registry, uint32_t id);
/* Removed requests are returned to the caller for timeout notification/free. */
GList *mt_pending_expire(GHashTable *registry, gint64 now);
#endif
